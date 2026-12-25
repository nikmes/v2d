#include "raylib.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

extern bool SaveFileData(const char *fileName, const void *data, int dataSize) __attribute__((weak));

#define R5G5B5A1_ALPHA_THRESHOLD 50

static int format_supported(int format)
{
    switch (format) {
    case PIXELFORMAT_UNCOMPRESSED_GRAYSCALE:
    case PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA:
    case PIXELFORMAT_UNCOMPRESSED_R5G6B5:
    case PIXELFORMAT_UNCOMPRESSED_R8G8B8:
    case PIXELFORMAT_UNCOMPRESSED_R5G5B5A1:
    case PIXELFORMAT_UNCOMPRESSED_R4G4B4A4:
    case PIXELFORMAT_UNCOMPRESSED_R8G8B8A8:
        return 1;
    default:
        return 0;
    }
}

Color GetPixelColor(const void *srcPtr, int format)
{
    Color c = { 0, 0, 0, 0 };
    if (!srcPtr) return c;
    switch (format) {
    case PIXELFORMAT_UNCOMPRESSED_GRAYSCALE: {
        unsigned char v = ((const unsigned char *)srcPtr)[0];
        c = (Color){ v, v, v, 255 };
        break;
    }
    case PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA: {
        const unsigned char *p = (const unsigned char *)srcPtr;
        c = (Color){ p[0], p[0], p[0], p[1] };
        break;
    }
    case PIXELFORMAT_UNCOMPRESSED_R5G6B5: {
        unsigned short v = ((const unsigned short *)srcPtr)[0];
        c.r = (unsigned char)((v >> 11) * 255 / 31);
        c.g = (unsigned char)(((v >> 5) & 0x3f) * 255 / 63);
        c.b = (unsigned char)((v & 0x1f) * 255 / 31);
        c.a = 255;
        break;
    }
    case PIXELFORMAT_UNCOMPRESSED_R5G5B5A1: {
        unsigned short v = ((const unsigned short *)srcPtr)[0];
        c.r = (unsigned char)((v >> 11) * 255 / 31);
        c.g = (unsigned char)(((v >> 6) & 0x1f) * 255 / 31);
        c.b = (unsigned char)(((v >> 1) & 0x1f) * 255 / 31);
        c.a = (v & 1) ? 255 : 0;
        break;
    }
    case PIXELFORMAT_UNCOMPRESSED_R4G4B4A4: {
        unsigned short v = ((const unsigned short *)srcPtr)[0];
        c.r = (unsigned char)((v >> 12) * 255 / 15);
        c.g = (unsigned char)(((v >> 8) & 0xf) * 255 / 15);
        c.b = (unsigned char)(((v >> 4) & 0xf) * 255 / 15);
        c.a = (unsigned char)((v & 0xf) * 255 / 15);
        break;
    }
    case PIXELFORMAT_UNCOMPRESSED_R8G8B8: {
        const unsigned char *p = (const unsigned char *)srcPtr;
        c = (Color){ p[0], p[1], p[2], 255 };
        break;
    }
    case PIXELFORMAT_UNCOMPRESSED_R8G8B8A8: {
        const unsigned char *p = (const unsigned char *)srcPtr;
        c = (Color){ p[0], p[1], p[2], p[3] };
        break;
    }
    default:
        break;
    }
    return c;
}

void SetPixelColor(void *dstPtr, Color color, int format)
{
    if (!dstPtr) return;
    switch (format) {
    case PIXELFORMAT_UNCOMPRESSED_GRAYSCALE: {
        float gray = ((float)color.r / 255.0f * 0.299f + (float)color.g / 255.0f * 0.587f +
                      (float)color.b / 255.0f * 0.114f) *
                     255.0f;
        ((unsigned char *)dstPtr)[0] = (unsigned char)gray;
        break;
    }
    case PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA: {
        float gray = ((float)color.r / 255.0f * 0.299f + (float)color.g / 255.0f * 0.587f +
                      (float)color.b / 255.0f * 0.114f) *
                     255.0f;
        ((unsigned char *)dstPtr)[0] = (unsigned char)gray;
        ((unsigned char *)dstPtr)[1] = color.a;
        break;
    }
    case PIXELFORMAT_UNCOMPRESSED_R5G6B5: {
        unsigned char r = (unsigned char)roundf((float)color.r / 255.0f * 31.0f);
        unsigned char g = (unsigned char)roundf((float)color.g / 255.0f * 63.0f);
        unsigned char b = (unsigned char)roundf((float)color.b / 255.0f * 31.0f);
        ((unsigned short *)dstPtr)[0] =
            (unsigned short)((r << 11) | (g << 5) | b);
        break;
    }
    case PIXELFORMAT_UNCOMPRESSED_R5G5B5A1: {
        unsigned char r = (unsigned char)roundf((float)color.r / 255.0f * 31.0f);
        unsigned char g = (unsigned char)roundf((float)color.g / 255.0f * 31.0f);
        unsigned char b = (unsigned char)roundf((float)color.b / 255.0f * 31.0f);
        unsigned char a = (color.a > R5G5B5A1_ALPHA_THRESHOLD) ? 1 : 0;
        ((unsigned short *)dstPtr)[0] =
            (unsigned short)((r << 11) | (g << 6) | (b << 1) | a);
        break;
    }
    case PIXELFORMAT_UNCOMPRESSED_R4G4B4A4: {
        unsigned char r = (unsigned char)roundf((float)color.r / 255.0f * 15.0f);
        unsigned char g = (unsigned char)roundf((float)color.g / 255.0f * 15.0f);
        unsigned char b = (unsigned char)roundf((float)color.b / 255.0f * 15.0f);
        unsigned char a = (unsigned char)roundf((float)color.a / 255.0f * 15.0f);
        ((unsigned short *)dstPtr)[0] =
            (unsigned short)((r << 12) | (g << 8) | (b << 4) | a);
        break;
    }
    case PIXELFORMAT_UNCOMPRESSED_R8G8B8: {
        unsigned char *p = (unsigned char *)dstPtr;
        p[0] = color.r;
        p[1] = color.g;
        p[2] = color.b;
        break;
    }
    case PIXELFORMAT_UNCOMPRESSED_R8G8B8A8: {
        unsigned char *p = (unsigned char *)dstPtr;
        p[0] = color.r;
        p[1] = color.g;
        p[2] = color.b;
        p[3] = color.a;
        break;
    }
    default:
        break;
    }
}

int GetPixelDataSize(int width, int height, int format)
{
    if (width <= 0 || height <= 0) return 0;
    int bpp = 0;
    switch (format) {
    case PIXELFORMAT_UNCOMPRESSED_GRAYSCALE: bpp = 8; break;
    case PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA:
    case PIXELFORMAT_UNCOMPRESSED_R5G6B5:
    case PIXELFORMAT_UNCOMPRESSED_R5G5B5A1:
    case PIXELFORMAT_UNCOMPRESSED_R4G4B4A4: bpp = 16; break;
    case PIXELFORMAT_UNCOMPRESSED_R8G8B8: bpp = 24; break;
    case PIXELFORMAT_UNCOMPRESSED_R8G8B8A8: bpp = 32; break;
    case PIXELFORMAT_UNCOMPRESSED_R32: bpp = 32; break;
    case PIXELFORMAT_UNCOMPRESSED_R32G32B32: bpp = 96; break;
    case PIXELFORMAT_UNCOMPRESSED_R32G32B32A32: bpp = 128; break;
    case PIXELFORMAT_UNCOMPRESSED_R16: bpp = 16; break;
    case PIXELFORMAT_UNCOMPRESSED_R16G16B16: bpp = 48; break;
    case PIXELFORMAT_UNCOMPRESSED_R16G16B16A16: bpp = 64; break;
    default: bpp = 0; break;
    }
    if (bpp == 0) return 0;
    return (int)(((unsigned long long)width * (unsigned long long)height * (unsigned long long)bpp) >> 3);
}

static unsigned char *pixel_at(Image *img, int x, int y)
{
    int bpp = GetPixelDataSize(1, 1, img->format);
    return (unsigned char *)img->data + ((size_t)y * (size_t)img->width + (size_t)x) * (size_t)bpp;
}

static Color image_get_color(Image img, int x, int y)
{
    return GetPixelColor(pixel_at(&img, x, y), img.format);
}

static void image_set_color(Image *img, int x, int y, Color c)
{
    SetPixelColor(pixel_at(img, x, y), c, img->format);
}

static Image image_alloc(int width, int height, int format)
{
    Image img = { 0 };
    int size = GetPixelDataSize(width, height, format);
    if (width <= 0 || height <= 0 || size <= 0) return img;
    img.data = MemAlloc((unsigned int)size);
    if (!img.data) return img;
    img.width = width;
    img.height = height;
    img.mipmaps = 1;
    img.format = format;
    return img;
}

void ImageFormat(Image *image, int newFormat)
{
    if (!image || !image->data || image->width <= 0 || image->height <= 0) return;
    if (image->format == newFormat) return;
    if (!format_supported(newFormat)) {
        TraceLog(LOG_WARNING, "IMAGE: ImageFormat: unsupported format %d", newFormat);
        return;
    }
    if (!format_supported(image->format)) {
        TraceLog(LOG_WARNING, "IMAGE: ImageFormat: source format %d unsupported", image->format);
        return;
    }
    int count = image->width * image->height;
    Color *pixels = (Color *)MemAlloc((unsigned int)((size_t)count * sizeof(Color)));
    if (!pixels) return;
    for (int y = 0; y < image->height; y++) {
        for (int x = 0; x < image->width; x++) {
            pixels[y * image->width + x] = image_get_color(*image, x, y);
        }
    }
    Image out = image_alloc(image->width, image->height, newFormat);
    if (!out.data) {
        MemFree(pixels);
        return;
    }
    for (int y = 0; y < out.height; y++) {
        for (int x = 0; x < out.width; x++) {
            image_set_color(&out, x, y, pixels[y * out.width + x]);
        }
    }
    MemFree(pixels);
    MemFree(image->data);
    *image = out;
}

Image ImageCopy(Image image)
{
    Image result = { 0 };
    if (!image.data || image.width <= 0 || image.height <= 0) return result;
    int size = GetPixelDataSize(image.width, image.height, image.format);
    if (size <= 0) return result;
    result = image_alloc(image.width, image.height, image.format);
    if (!result.data) return result;
    memcpy(result.data, image.data, (size_t)size);
    return result;
}

Image ImageFromImage(Image image, Rectangle rec)
{
    Image result = { 0 };
    if (!image.data || image.width <= 0 || image.height <= 0) return result;
    if (!format_supported(image.format)) return result;
    if (rec.x < 0 || rec.y < 0 || rec.width <= 0 || rec.height <= 0) return result;
    int x0 = (int)rec.x;
    int y0 = (int)rec.y;
    int w = (int)rec.width;
    int h = (int)rec.height;
    if (x0 + w > image.width || y0 + h > image.height) return result;
    result = image_alloc(w, h, image.format);
    if (!result.data) return result;
    int bpp = GetPixelDataSize(1, 1, image.format);
    for (int y = 0; y < h; y++) {
        memcpy((unsigned char *)result.data + (size_t)y * (size_t)w * (size_t)bpp,
               (unsigned char *)image.data + ((size_t)(y + y0) * (size_t)image.width + (size_t)x0) * (size_t)bpp,
               (size_t)w * (size_t)bpp);
    }
    return result;
}

Image ImageFromChannel(Image image, int selectedChannel)
{
    Image result = { 0 };
    if (!image.data || image.width <= 0 || image.height <= 0) return result;
    if (!format_supported(image.format)) return result;
    if (selectedChannel < 0) selectedChannel = 0;
    if (selectedChannel > 3) selectedChannel = 3;
    result = image_alloc(image.width, image.height, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
    if (!result.data) return result;
    for (int y = 0; y < image.height; y++) {
        for (int x = 0; x < image.width; x++) {
            Color c = image_get_color(image, x, y);
            unsigned char v = 0;
            switch (selectedChannel) {
            case 0: v = c.r; break;
            case 1: v = c.g; break;
            case 2: v = c.b; break;
            default: v = c.a; break;
            }
            ((unsigned char *)result.data)[y * result.width + x] = v;
        }
    }
    return result;
}

void ImageCrop(Image *image, Rectangle crop)
{
    if (!image || !image->data || image->width <= 0 || image->height <= 0) return;
    if (!format_supported(image->format)) return;
    if (crop.x < 0) {
        crop.width += crop.x;
        crop.x = 0;
    }
    if (crop.y < 0) {
        crop.height += crop.y;
        crop.y = 0;
    }
    if ((crop.x + crop.width) > (float)image->width) crop.width = (float)image->width - crop.x;
    if ((crop.y + crop.height) > (float)image->height) crop.height = (float)image->height - crop.y;
    if (crop.x > (float)image->width || crop.y > (float)image->height || crop.width <= 0.0f ||
        crop.height <= 0.0f)
        return;
    Image from = ImageFromImage(*image, crop);
    if (!from.data) return;
    MemFree(image->data);
    *image = from;
}

void ImageResizeNN(Image *image, int newWidth, int newHeight)
{
    if (!image || !image->data || image->width <= 0 || image->height <= 0) return;
    if (newWidth <= 0 || newHeight <= 0) return;
    if (!format_supported(image->format)) return;
    Image out = image_alloc(newWidth, newHeight, image->format);
    if (!out.data) return;
    for (int y = 0; y < newHeight; y++) {
        int sy = (int)((float)y * (float)image->height / (float)newHeight);
        if (sy >= image->height) sy = image->height - 1;
        for (int x = 0; x < newWidth; x++) {
            int sx = (int)((float)x * (float)image->width / (float)newWidth);
            if (sx >= image->width) sx = image->width - 1;
            image_set_color(&out, x, y, image_get_color(*image, sx, sy));
        }
    }
    MemFree(image->data);
    *image = out;
}

void ImageResize(Image *image, int newWidth, int newHeight)
{
    if (!image || !image->data || image->width <= 0 || image->height <= 0) return;
    if (newWidth <= 0 || newHeight <= 0) return;
    if (!format_supported(image->format)) return;
    Image out = image_alloc(newWidth, newHeight, image->format);
    if (!out.data) return;
    int ow = image->width;
    int oh = image->height;
    for (int y = 0; y < newHeight; y++) {
        float fy = ((float)y + 0.5f) * (float)oh / (float)newHeight - 0.5f;
        int y0 = (int)floorf(fy);
        float ty = fy - (float)y0;
        int y1 = y0 + 1;
        if (y0 < 0) y0 = 0;
        if (y1 >= oh) y1 = oh - 1;
        if (y0 >= oh) y0 = oh - 1;
        for (int x = 0; x < newWidth; x++) {
            float fx = ((float)x + 0.5f) * (float)ow / (float)newWidth - 0.5f;
            int x0 = (int)floorf(fx);
            float tx = fx - (float)x0;
            int x1 = x0 + 1;
            if (x0 < 0) x0 = 0;
            if (x1 >= ow) x1 = ow - 1;
            if (x0 >= ow) x0 = ow - 1;
            Color c00 = image_get_color(*image, x0, y0);
            Color c10 = image_get_color(*image, x1, y0);
            Color c01 = image_get_color(*image, x0, y1);
            Color c11 = image_get_color(*image, x1, y1);
            Color c;
            c.r = (unsigned char)((c00.r * (1.0f - tx) + c10.r * tx) * (1.0f - ty) +
                                  (c01.r * (1.0f - tx) + c11.r * tx) * ty);
            c.g = (unsigned char)((c00.g * (1.0f - tx) + c10.g * tx) * (1.0f - ty) +
                                  (c01.g * (1.0f - tx) + c11.g * tx) * ty);
            c.b = (unsigned char)((c00.b * (1.0f - tx) + c10.b * tx) * (1.0f - ty) +
                                  (c01.b * (1.0f - tx) + c11.b * tx) * ty);
            c.a = (unsigned char)((c00.a * (1.0f - tx) + c10.a * tx) * (1.0f - ty) +
                                  (c01.a * (1.0f - tx) + c11.a * tx) * ty);
            image_set_color(&out, x, y, c);
        }
    }
    MemFree(image->data);
    *image = out;
}

void ImageResizeCanvas(Image *image, int newWidth, int newHeight, int offsetX, int offsetY,
                       Color fill)
{
    if (!image || !image->data || image->width <= 0 || image->height <= 0) return;
    if (newWidth <= 0 || newHeight <= 0) return;
    if (!format_supported(image->format)) return;
    if (newWidth == image->width && newHeight == image->height) return;
    Image out = image_alloc(newWidth, newHeight, image->format);
    if (!out.data) return;
    for (int y = 0; y < newHeight; y++) {
        for (int x = 0; x < newWidth; x++) {
            int sx = x - offsetX;
            int sy = y - offsetY;
            if (sx >= 0 && sx < image->width && sy >= 0 && sy < image->height) {
                image_set_color(&out, x, y, image_get_color(*image, sx, sy));
            } else {
                image_set_color(&out, x, y, fill);
            }
        }
    }
    MemFree(image->data);
    *image = out;
}

static int next_pot_int(int v)
{
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}

void ImageToPOT(Image *image, Color fill)
{
    if (!image || !image->data) return;
    int w = next_pot_int(image->width);
    int h = next_pot_int(image->height);
    if (w == image->width && h == image->height) return;
    ImageResizeCanvas(image, w, h, 0, 0, fill);
}

void ImageFlipHorizontal(Image *image)
{
    if (!image || !image->data || !format_supported(image->format)) return;
    for (int y = 0; y < image->height; y++) {
        for (int x = 0; x < image->width / 2; x++) {
            int x2 = image->width - 1 - x;
            Color a = image_get_color(*image, x, y);
            Color b = image_get_color(*image, x2, y);
            image_set_color(image, x, y, b);
            image_set_color(image, x2, y, a);
        }
    }
}

void ImageFlipVertical(Image *image)
{
    if (!image || !image->data || !format_supported(image->format)) return;
    for (int y = 0; y < image->height / 2; y++) {
        int y2 = image->height - 1 - y;
        for (int x = 0; x < image->width; x++) {
            Color a = image_get_color(*image, x, y);
            Color b = image_get_color(*image, x, y2);
            image_set_color(image, x, y, b);
            image_set_color(image, x, y2, a);
        }
    }
}

void ImageRotate(Image *image, int degrees)
{
    if (!image || !image->data || image->width <= 0 || image->height <= 0) return;
    if (!format_supported(image->format)) return;
    int deg = degrees % 360;
    if (deg < 0) deg += 360;
    if (deg == 0) return;
    if (deg != 90 && deg != 180 && deg != 270) {
        TraceLog(LOG_WARNING, "IMAGE: ImageRotate only supports multiples of 90 degrees");
        return;
    }
    int ow = image->width;
    int oh = image->height;
    int nw = (deg == 180) ? ow : oh;
    int nh = (deg == 180) ? oh : ow;
    Image out = image_alloc(nw, nh, image->format);
    if (!out.data) return;
    for (int y = 0; y < oh; y++) {
        for (int x = 0; x < ow; x++) {
            int dx, dy;
            if (deg == 90) {
                dx = oh - 1 - y;
                dy = x;
            } else if (deg == 180) {
                dx = ow - 1 - x;
                dy = oh - 1 - y;
            } else {
                dx = y;
                dy = ow - 1 - x;
            }
            image_set_color(&out, dx, dy, image_get_color(*image, x, y));
        }
    }
    MemFree(image->data);
    *image = out;
}

void ImageRotateCW(Image *image) { ImageRotate(image, 90); }
void ImageRotateCCW(Image *image) { ImageRotate(image, 270); }

static void image_for_each_color(Image *image, Color (*fn)(Color, const void *), const void *ctx)
{
    if (!image || !image->data || !format_supported(image->format)) return;
    for (int y = 0; y < image->height; y++) {
        for (int x = 0; x < image->width; x++) {
            Color c = image_get_color(*image, x, y);
            image_set_color(image, x, y, fn(c, ctx));
        }
    }
}

static Color fn_tint(Color c, const void *ctx)
{
    return ColorTint(c, *(const Color *)ctx);
}
static Color fn_invert(Color c, const void *ctx)
{
    (void)ctx;
    c.r = (unsigned char)(255 - c.r);
    c.g = (unsigned char)(255 - c.g);
    c.b = (unsigned char)(255 - c.b);
    return c;
}
static Color fn_contrast(Color c, const void *ctx)
{
    float factor = *(const float *)ctx;
    float r = ((float)c.r / 255.0f - 0.5f) * factor + 0.5f;
    float g = ((float)c.g / 255.0f - 0.5f) * factor + 0.5f;
    float b = ((float)c.b / 255.0f - 0.5f) * factor + 0.5f;
    r = r * 255.0f;
    g = g * 255.0f;
    b = b * 255.0f;
    if (r < 0.0f) r = 0.0f;
    if (r > 255.0f) r = 255.0f;
    if (g < 0.0f) g = 0.0f;
    if (g > 255.0f) g = 255.0f;
    if (b < 0.0f) b = 0.0f;
    if (b > 255.0f) b = 255.0f;
    c.r = (unsigned char)r;
    c.g = (unsigned char)g;
    c.b = (unsigned char)b;
    return c;
}
static Color fn_brightness(Color c, const void *ctx)
{
    int v = *(const int *)ctx;
    int r = (int)c.r + v;
    int g = (int)c.g + v;
    int b = (int)c.b + v;
    c.r = (unsigned char)(r < 0 ? 0 : (r > 255 ? 255 : r));
    c.g = (unsigned char)(g < 0 ? 0 : (g > 255 ? 255 : g));
    c.b = (unsigned char)(b < 0 ? 0 : (b > 255 ? 255 : b));
    return c;
}

void ImageColorTint(Image *image, Color color) { image_for_each_color(image, fn_tint, &color); }
void ImageColorInvert(Image *image) { image_for_each_color(image, fn_invert, NULL); }

void ImageColorGrayscale(Image *image)
{
    ImageFormat(image, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
}

void ImageColorContrast(Image *image, int contrast)
{
    if (contrast < -100) contrast = -100;
    if (contrast > 100) contrast = 100;
    float factor = (100.0f + (float)contrast) / 100.0f;
    factor *= factor;
    image_for_each_color(image, fn_contrast, &factor);
}

void ImageColorBrightness(Image *image, int brightness)
{
    if (brightness < -255) brightness = -255;
    if (brightness > 255) brightness = 255;
    image_for_each_color(image, fn_brightness, &brightness);
}

void ImageColorReplace(Image *image, Color color, Color replace)
{
    if (!image || !image->data || !format_supported(image->format)) return;
    for (int y = 0; y < image->height; y++) {
        for (int x = 0; x < image->width; x++) {
            Color c = image_get_color(*image, x, y);
            if (c.r == color.r && c.g == color.g && c.b == color.b && c.a == color.a) {
                image_set_color(image, x, y, replace);
            }
        }
    }
}

void ImageAlphaClear(Image *image, Color color, float threshold)
{
    if (!image || !image->data || !format_supported(image->format)) return;
    if (threshold < 0.0f) threshold = 0.0f;
    if (threshold > 1.0f) threshold = 1.0f;
    unsigned char tv = (unsigned char)(threshold * 255.0f);
    for (int y = 0; y < image->height; y++) {
        for (int x = 0; x < image->width; x++) {
            Color c = image_get_color(*image, x, y);
            if (c.a <= tv) image_set_color(image, x, y, color);
        }
    }
}

Rectangle GetImageAlphaBorder(Image image, float threshold)
{
    Rectangle crop = { 0 };
    if (!image.data || !format_supported(image.format)) return crop;
    int xMin = 65536, xMax = 0, yMin = 65536, yMax = 0;
    int th = (int)(threshold * 255.0f);
    for (int y = 0; y < image.height; y++) {
        for (int x = 0; x < image.width; x++) {
            Color c = image_get_color(image, x, y);
            if ((int)c.a > th) {
                if (x < xMin) xMin = x;
                if (x > xMax) xMax = x;
                if (y < yMin) yMin = y;
                if (y > yMax) yMax = y;
            }
        }
    }
    if (xMin != 65536)
        crop = (Rectangle){ (float)xMin, (float)yMin, (float)((xMax + 1) - xMin),
                            (float)((yMax + 1) - yMin) };
    return crop;
}

void ImageAlphaCrop(Image *image, float threshold)
{
    if (!image || !image->data) return;
    Rectangle crop = GetImageAlphaBorder(*image, threshold);
    if ((int)crop.width != 0 && (int)crop.height != 0) ImageCrop(image, crop);
}

void ImageAlphaMask(Image *image, Image alphaMask)
{
    if (!image || !image->data || !alphaMask.data) return;
    if (image->width != alphaMask.width || image->height != alphaMask.height) {
        TraceLog(LOG_WARNING, "IMAGE: Alpha mask must be same size as image");
        return;
    }
    Image mask = ImageCopy(alphaMask);
    if (!mask.data) return;
    if (mask.format != PIXELFORMAT_UNCOMPRESSED_GRAYSCALE) {
        ImageFormat(&mask, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
    }
    if (image->format == PIXELFORMAT_UNCOMPRESSED_GRAYSCALE) {
        ImageFormat(image, PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA);
    } else if (image->format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) {
        ImageFormat(image, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    }
    int n = image->width * image->height;
    for (int i = 0; i < n; i++) {
        Color c = image_get_color(*image, i % image->width, i / image->width);
        unsigned char mv = ((unsigned char *)mask.data)[i];
        if (image->format == PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA) {
            image_set_color(image, i % image->width, i / image->width,
                            (Color){ c.r, c.r, c.r, mv });
        } else {
            c.a = mv;
            image_set_color(image, i % image->width, i / image->width, c);
        }
    }
    UnloadImage(mask);
}

void ImageAlphaPremultiply(Image *image)
{
    if (!image || !image->data || !format_supported(image->format)) return;
    for (int y = 0; y < image->height; y++) {
        for (int x = 0; x < image->width; x++) {
            Color c = image_get_color(*image, x, y);
            if (c.a == 0) {
                c.r = c.g = c.b = 0;
            } else if (c.a < 255) {
                float a = (float)c.a / 255.0f;
                c.r = (unsigned char)((float)c.r * a);
                c.g = (unsigned char)((float)c.g * a);
                c.b = (unsigned char)((float)c.b * a);
            }
            image_set_color(image, x, y, c);
        }
    }
}

void ImageMipmaps(Image *image)
{
    (void)image;
    /* v2d generates the mip chain when uploading a texture; image mip data is not stored. */
}

void ImageClearBackground(Image *dst, Color color)
{
    if (!dst || !dst->data || !format_supported(dst->format)) return;
    for (int y = 0; y < dst->height; y++) {
        for (int x = 0; x < dst->width; x++) image_set_color(dst, x, y, color);
    }
}

Color *LoadImageColors(Image image)
{
    if (!image.data || image.width <= 0 || image.height <= 0) return NULL;
    if (!format_supported(image.format)) return NULL;
    Color *pixels = (Color *)MemAlloc((unsigned int)((size_t)image.width * (size_t)image.height * sizeof(Color)));
    if (!pixels) return NULL;
    for (int y = 0; y < image.height; y++) {
        for (int x = 0; x < image.width; x++) {
            pixels[y * image.width + x] = image_get_color(image, x, y);
        }
    }
    return pixels;
}

void UnloadImageColors(Color *colors)
{
    MemFree(colors);
}

Color *LoadImagePalette(Image image, int maxPaletteSize, int *colorCount)
{
    if (colorCount) *colorCount = 0;
    if (maxPaletteSize <= 0) return NULL;
    Color *pixels = LoadImageColors(image);
    if (!pixels) return NULL;
    Color *palette = (Color *)MemAlloc((unsigned int)((size_t)maxPaletteSize * sizeof(Color)));
    if (!palette) {
        MemFree(pixels);
        return NULL;
    }
    for (int i = 0; i < maxPaletteSize; i++) palette[i] = BLANK;
    int palCount = 0;
    int total = image.width * image.height;
    for (int i = 0; i < total; i++) {
        if (pixels[i].a == 0) continue;
        int found = 0;
        for (int j = 0; j < maxPaletteSize; j++) {
            if (ColorIsEqual(pixels[i], palette[j])) {
                found = 1;
                break;
            }
        }
        if (!found) {
            palette[palCount++] = pixels[i];
            if (palCount >= maxPaletteSize) break;
        }
    }
    MemFree(pixels);
    if (colorCount) *colorCount = palCount;
    return palette;
}

void UnloadImagePalette(Color *colors)
{
    MemFree(colors);
}

Color GetImageColor(Image image, int x, int y)
{
    Color c = { 0, 0, 0, 0 };
    if (!image.data || !format_supported(image.format)) return c;
    if (x < 0 || x >= image.width || y < 0 || y >= image.height) return c;
    return image_get_color(image, x, y);
}

/* ---- generators ---- */

Image GenImageColor(int width, int height, Color color)
{
    Image image = image_alloc(width, height, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if (!image.data) return image;
    Color *pixels = (Color *)image.data;
    for (int i = 0; i < width * height; i++) pixels[i] = color;
    return image;
}

Image GenImageChecked(int width, int height, int checksX, int checksY, Color col1, Color col2)
{
    if (checksX <= 0) checksX = 1;
    if (checksY <= 0) checksY = 1;
    Image image = image_alloc(width, height, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if (!image.data) return image;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            Color c = ((x / checksX + y / checksY) % 2 == 0) ? col1 : col2;
            ((Color *)image.data)[y * width + x] = c;
        }
    }
    return image;
}

static unsigned char lerp_channel(int a, int b, float t)
{
    float v = (float)b * t + (float)a * (1.0f - t);
    if (v < 0.0f) v = 0.0f;
    if (v > 255.0f) v = 255.0f;
    return (unsigned char)v;
}

Image GenImageGradientLinear(int width, int height, int direction, Color start, Color end)
{
    Image image = image_alloc(width, height, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if (!image.data) return image;
    float radianDirection = (float)(90 - direction) / 180.0f * PI;
    float cosDir = cosf(radianDirection);
    float sinDir = sinf(radianDirection);
    float startingPos = 0.5f - (cosDir * (float)width / 2.0f) - (sinDir * (float)height / 2.0f);
    int sameSign = (signbit(sinDir) != 0) == (signbit(cosDir) != 0);
    float maxPosValue = sameSign ? fabsf(startingPos)
                                 : fabsf(startingPos + (float)width * cosDir);
    if (maxPosValue < 1e-6f) maxPosValue = 1e-6f;
    for (int i = 0; i < width; i++) {
        for (int j = 0; j < height; j++) {
            float pos = (startingPos + ((float)i * cosDir + (float)j * sinDir)) / maxPosValue;
            float factor = pos;
            if (factor > 1.0f) factor = 1.0f;
            if (factor < -1.0f) factor = -1.0f;
            factor = factor / 2.0f + 0.5f;
            Color c;
            c.r = lerp_channel(start.r, end.r, factor);
            c.g = lerp_channel(start.g, end.g, factor);
            c.b = lerp_channel(start.b, end.b, factor);
            c.a = lerp_channel(start.a, end.a, factor);
            ((Color *)image.data)[j * width + i] = c;
        }
    }
    return image;
}

Image GenImageGradientRadial(int width, int height, float density, Color inner, Color outer)
{
    Image image = image_alloc(width, height, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if (!image.data) return image;
    if (density < 0.0f) density = 0.0f;
    if (density > 1.0f) density = 1.0f;
    float radius = (width < height) ? (float)width / 2.0f : (float)height / 2.0f;
    float cx = (float)width / 2.0f;
    float cy = (float)height / 2.0f;
    float denom = radius * (1.0f - density);
    if (denom < 1e-6f) denom = 1e-6f;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            float dist = hypotf((float)x - cx, (float)y - cy);
            float factor = (dist - radius * density) / denom;
            if (factor < 0.0f) factor = 0.0f;
            if (factor > 1.0f) factor = 1.0f;
            Color c;
            c.r = lerp_channel(inner.r, outer.r, factor);
            c.g = lerp_channel(inner.g, outer.g, factor);
            c.b = lerp_channel(inner.b, outer.b, factor);
            c.a = lerp_channel(inner.a, outer.a, factor);
            ((Color *)image.data)[y * width + x] = c;
        }
    }
    return image;
}

Image GenImageGradientSquare(int width, int height, float density, Color inner, Color outer)
{
    Image image = image_alloc(width, height, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if (!image.data) return image;
    if (density < 0.0f) density = 0.0f;
    if (density > 1.0f) density = 1.0f;
    float cx = (float)width / 2.0f;
    float cy = (float)height / 2.0f;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            float nx = cx > 0.0f ? fabsf((float)x - cx) / cx : 0.0f;
            float ny = cy > 0.0f ? fabsf((float)y - cy) / cy : 0.0f;
            float manhattan = fmaxf(nx, ny);
            float factor = (manhattan - density) / (1.0f - density);
            if (factor < 0.0f) factor = 0.0f;
            if (factor > 1.0f) factor = 1.0f;
            Color c;
            c.r = lerp_channel(inner.r, outer.r, factor);
            c.g = lerp_channel(inner.g, outer.g, factor);
            c.b = lerp_channel(inner.b, outer.b, factor);
            c.a = lerp_channel(inner.a, outer.a, factor);
            ((Color *)image.data)[y * width + x] = c;
        }
    }
    return image;
}

Image GenImageWhiteNoise(int width, int height, float factor)
{
    Image image = image_alloc(width, height, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if (!image.data) return image;
    for (int i = 0; i < width * height; i++) {
        if (GetRandomValue(0, 99) < (int)(factor * 100.0f)) ((Color *)image.data)[i] = WHITE;
        else ((Color *)image.data)[i] = BLACK;
    }
    return image;
}

static float hash2(int x, int y)
{
    unsigned int h = (unsigned int)x * 374761393u + (unsigned int)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}

static float value_noise(float x, float y)
{
    int xi = (int)floorf(x);
    int yi = (int)floorf(y);
    float fx = x - (float)xi;
    float fy = y - (float)yi;
    float u = fx * fx * (3.0f - 2.0f * fx);
    float v = fy * fy * (3.0f - 2.0f * fy);
    float a = hash2(xi, yi);
    float b = hash2(xi + 1, yi);
    float c = hash2(xi, yi + 1);
    float d = hash2(xi + 1, yi + 1);
    return (a * (1.0f - u) + b * u) * (1.0f - v) + (c * (1.0f - u) + d * u) * v;
}

Image GenImagePerlinNoise(int width, int height, int offsetX, int offsetY, float scale)
{
    Image image = image_alloc(width, height, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if (!image.data) return image;
    float aspectRatio = (float)width / (float)height;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            float nx = (float)(x + offsetX) * (scale / (float)width);
            float ny = (float)(y + offsetY) * (scale / (float)height);
            if (width > height) nx *= aspectRatio;
            else ny /= aspectRatio;
            float amp = 0.5f;
            float freq = 1.0f;
            float sum = 0.0f;
            float norm = 0.0f;
            for (int o = 0; o < 6; o++) {
                sum += value_noise(nx * freq, ny * freq) * amp;
                norm += amp;
                amp *= 0.5f;
                freq *= 2.0f;
            }
            float p = norm > 0.0f ? sum / norm : 0.0f;
            unsigned char intensity = (unsigned char)(p * 255.0f);
            ((Color *)image.data)[y * width + x] = (Color){ intensity, intensity, intensity, 255 };
        }
    }
    return image;
}

Image GenImageCellular(int width, int height, int tileSize)
{
    Image image = image_alloc(width, height, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if (!image.data) return image;
    if (tileSize < 1) tileSize = 1;
    int seedsPerRow = width / tileSize;
    int seedsPerCol = height / tileSize;
    if (seedsPerRow < 1) seedsPerRow = 1;
    if (seedsPerCol < 1) seedsPerCol = 1;
    int seedCount = seedsPerRow * seedsPerCol;
    Vector2 *seeds = (Vector2 *)MemAlloc((unsigned int)((size_t)seedCount * sizeof(Vector2)));
    if (!seeds) {
        UnloadImage(image);
        return (Image){ 0 };
    }
    for (int i = 0; i < seedCount; i++) {
        int sy = (i / seedsPerRow) * tileSize + GetRandomValue(0, tileSize - 1);
        int sx = (i % seedsPerRow) * tileSize + GetRandomValue(0, tileSize - 1);
        seeds[i] = (Vector2){ (float)sx, (float)sy };
    }
    for (int y = 0; y < height; y++) {
        int tileY = y / tileSize;
        for (int x = 0; x < width; x++) {
            int tileX = x / tileSize;
            float minDistance = 65536.0f;
            for (int i = -1; i < 2; i++) {
                if (tileX + i < 0 || tileX + i >= seedsPerRow) continue;
                for (int j = -1; j < 2; j++) {
                    if (tileY + j < 0 || tileY + j >= seedsPerCol) continue;
                    Vector2 ns = seeds[(tileY + j) * seedsPerRow + tileX + i];
                    float dist = hypotf((float)x - ns.x, (float)y - ns.y);
                    if (dist < minDistance) minDistance = dist;
                }
            }
            int intensity = (int)(minDistance * 256.0f / (float)tileSize);
            if (intensity > 255) intensity = 255;
            unsigned char v = (unsigned char)intensity;
            ((Color *)image.data)[y * width + x] = (Color){ v, v, v, 255 };
        }
    }
    MemFree(seeds);
    return image;
}

/* ---- PNG export ---- */

struct PngBuf {
    unsigned char *data;
    int size;
    int cap;
    int oom;
};

static void png_mem_write(void *ctx, void *data, int size)
{
    struct PngBuf *b = (struct PngBuf *)ctx;
    if (b->oom || size <= 0) return;
    if (b->size + size > b->cap) {
        int ncap = b->cap ? b->cap : 4096;
        while (ncap < b->size + size) ncap *= 2;
        unsigned char *nd = (unsigned char *)realloc(b->data, (size_t)ncap);
        if (!nd) {
            b->oom = 1;
            return;
        }
        b->data = nd;
        b->cap = ncap;
    }
    memcpy(b->data + b->size, data, (size_t)size);
    b->size += size;
}

static int is_png_type(const char *fileType)
{
    if (!fileType) return 0;
    const char *p = fileType;
    if (*p == '.') p++;
    char buf[8];
    size_t n = strlen(p);
    if (n >= sizeof(buf)) return 0;
    for (size_t i = 0; i <= n; i++) {
        char c = p[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        buf[i] = c;
    }
    return strcmp(buf, "png") == 0;
}

unsigned char *ExportImageToMemory(Image image, const char *fileType, int *fileSize)
{
    if (fileSize) *fileSize = 0;
    if (!is_png_type(fileType)) {
        TraceLog(LOG_WARNING, "IMAGE: ExportImageToMemory: only PNG export is supported");
        return NULL;
    }
    if (!image.data || image.width <= 0 || image.height <= 0) return NULL;
    Image src = image;
    int converted = 0;
    if (image.format != PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) {
        src = ImageCopy(image);
        if (!src.data) return NULL;
        ImageFormat(&src, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        if (!src.data) return NULL;
        converted = 1;
    }
    struct PngBuf buf = { NULL, 0, 0, 0 };
    int ok = stbi_write_png_to_func(png_mem_write, &buf, src.width, src.height, 4, src.data,
                                    src.width * 4);
    if (converted) UnloadImage(src);
    if (!ok || buf.oom) {
        free(buf.data);
        return NULL;
    }
    if (fileSize) *fileSize = buf.size;
    return buf.data;
}

bool ExportImage(Image image, const char *fileName)
{
    if (!fileName || !SaveFileData) return false;
    const char *ext = GetFileExtension(fileName);
    if (!is_png_type(ext ? ext : "png")) {
        TraceLog(LOG_WARNING, "IMAGE: ExportImage: only PNG export is supported");
        return false;
    }
    int size = 0;
    unsigned char *data = ExportImageToMemory(image, ".png", &size);
    if (!data || size <= 0) {
        if (data) free(data);
        return false;
    }
    bool ok = SaveFileData(fileName, data, size);
    free(data);
    return ok;
}
