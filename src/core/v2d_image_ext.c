#include "raylib.h"
#include "v2d_error.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stb_image.h"

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));
extern unsigned char *LoadFileData(const char *fileName, int *dataSize) __attribute__((weak));
extern void UnloadFileData(unsigned char *data) __attribute__((weak));
extern bool SaveFileText(const char *fileName, const char *text) __attribute__((weak));
extern const char *GetFileNameWithoutExt(const char *filePath) __attribute__((weak));

static void ext_log(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

static int ext_format_supported(int format)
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

/* ---- image text ---- */

Image ImageTextEx(Font font, const char *text, float fontSize, float spacing, Color tint)
{
    Image empty;
    memset(&empty, 0, sizeof(empty));
    if (!text || text[0] == '\0' || fontSize <= 0.0f) return empty;
    if (font.texture.id == 0u || !font.glyphs || !font.recs || font.glyphCount <= 0) {
        font = GetFontDefault();
    }
    if (font.texture.id == 0u || !font.glyphs || !font.recs || font.glyphCount <= 0 ||
        font.baseSize <= 0) {
        return empty;
    }

    int textLength = (int)strlen(text);
    Vector2 imSize = MeasureTextEx(font, text, (float)font.baseSize, spacing);
    Vector2 textSize = MeasureTextEx(font, text, fontSize, spacing);
    int lineBreakCount = 0;
    for (int i = 0; i < textLength; i++) {
        if (text[i] == '\n') lineBreakCount++;
    }
    float lineSpacing = 0.0f;
    if (lineBreakCount > 0) lineSpacing = (textSize.y - fontSize) / (float)lineBreakCount - fontSize;
    float lineStep = (float)font.baseSize + lineSpacing * (float)font.baseSize / fontSize;

    int width = (int)imSize.x;
    int height = font.baseSize + (int)((float)lineBreakCount * lineStep);
    if (width <= 0 || height <= 0) return empty;
    Image imText = GenImageColor(width, height, BLANK);
    if (!imText.data) return empty;

    int textOffsetX = 0;
    int textOffsetY = 0;
    int lineIndex = 0;
    for (int i = 0; i < textLength;) {
        int bytes = 0;
        int codepoint = GetCodepointNext(&text[i], &bytes);
        if (bytes <= 0) bytes = 1;
        int index = GetGlyphIndex(font, codepoint);
        if (codepoint == '\n') {
            lineIndex++;
            textOffsetY = (int)((float)lineIndex * lineStep);
            textOffsetX = 0;
        } else if (index >= 0 && index < font.glyphCount) {
            if (codepoint != ' ' && codepoint != '\t') {
                const GlyphInfo *g = &font.glyphs[index];
                if (g->image.data && g->image.width > 0 && g->image.height > 0) {
                    Rectangle src = { 0.0f, 0.0f, (float)g->image.width, (float)g->image.height };
                    Rectangle rec = {
                        (float)(textOffsetX + g->offsetX),
                        (float)(textOffsetY + g->offsetY),
                        (float)g->image.width,
                        (float)g->image.height
                    };
                    ImageDrawImagePro(&imText, g->image, src, rec, (Vector2){ 0, 0 }, 0.0f, tint);
                }
            }
            if (font.glyphs[index].advanceX == 0) {
                textOffsetX += (int)(font.recs[index].width + spacing);
            } else {
                textOffsetX += font.glyphs[index].advanceX + (int)spacing;
            }
        }
        i += bytes;
    }

    if (fontSize != (float)font.baseSize) {
        float scaleFactor = fontSize / (float)font.baseSize;
        int nw = (int)((float)imText.width * scaleFactor);
        int nh = (int)((float)imText.height * scaleFactor);
        if (nw < 1) nw = 1;
        if (nh < 1) nh = 1;
        if (font.texture.id == GetFontDefault().texture.id) ImageResizeNN(&imText, nw, nh);
        else ImageResize(&imText, nw, nh);
    }
    return imText;
}

Image ImageText(const char *text, int fontSize, Color color)
{
    return ImageTextEx(GetFontDefault(), text, (float)fontSize, 1.0f, color);
}

void ImageDrawTextPro(Image *dst, Font font, const char *text, Vector2 position, Vector2 origin,
                      float rotation, float fontSize, float spacing, Color tint)
{
    Image imText = ImageTextEx(font, text, fontSize, spacing, tint);
    if (!imText.data) return;
    Rectangle srcRec = { 0.0f, 0.0f, (float)imText.width, (float)imText.height };
    Rectangle dstRec = { position.x, position.y, (float)imText.width, (float)imText.height };
    ImageDrawImagePro(dst, imText, srcRec, dstRec, origin, rotation, WHITE);
    UnloadImage(imText);
}

void ImageDrawTextEx(Image *dst, Font font, const char *text, Vector2 position, float fontSize,
                     float spacing, Color tint)
{
    ImageDrawTextPro(dst, font, text, position, (Vector2){ 0, 0 }, 0.0f, fontSize, spacing, tint);
}

void ImageDrawText(Image *dst, const char *text, int posX, int posY, int fontSize, Color color)
{
    ImageDrawTextEx(dst, GetFontDefault(), text, (Vector2){ (float)posX, (float)posY },
                    (float)fontSize, 1.0f, color);
}

Image GenImageText(int width, int height, const char *text)
{
    Image image;
    memset(&image, 0, sizeof(image));
    if (width <= 0 || height <= 0) return image;
    size_t imageSize = (size_t)width * (size_t)height;
    image.data = calloc(imageSize, 1);
    if (!image.data) return image;
    image.width = width;
    image.height = height;
    image.mipmaps = 1;
    image.format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE;
    if (text) {
        size_t len = strlen(text);
        memcpy(image.data, text, len > imageSize ? imageSize : len);
    }
    return image;
}

/* ---- image loading: raw / animated gif ---- */

Image LoadImageRaw(const char *fileName, int width, int height, int format, int headerSize)
{
    Image image;
    memset(&image, 0, sizeof(image));
    if (!fileName || width <= 0 || height <= 0) return image;
    if (!ext_format_supported(format)) {
        ext_log(LOG_WARNING, "IMAGE: LoadImageRaw: unsupported format %d", format);
        return image;
    }
    if (!LoadFileData || !UnloadFileData) return image;
    int size = GetPixelDataSize(width, height, format);
    if (size <= 0) return image;
    if (headerSize < 0) headerSize = 0;
    int dataSize = 0;
    unsigned char *fileData = LoadFileData(fileName, &dataSize);
    if (!fileData || dataSize <= 0) {
        if (fileData) UnloadFileData(fileData);
        return image;
    }
    if (headerSize + size > dataSize) {
        ext_log(LOG_WARNING, "IMAGE: LoadImageRaw: file too small (%d bytes, need %d+%d)",
                dataSize, headerSize, size);
        UnloadFileData(fileData);
        return image;
    }
    image.data = calloc((size_t)size, 1);
    if (!image.data) {
        UnloadFileData(fileData);
        return image;
    }
    memcpy(image.data, fileData + headerSize, (size_t)size);
    image.width = width;
    image.height = height;
    image.mipmaps = 1;
    image.format = format;
    UnloadFileData(fileData);
    return image;
}

static int ext_is_gif(const char *fileType)
{
    if (!fileType) return 0;
    char a[6];
    size_t n = strlen(fileType);
    if (n >= sizeof(a)) n = sizeof(a) - 1;
    for (size_t i = 0; i < n; i++) {
        char c = fileType[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        a[i] = c;
    }
    a[n] = '\0';
    return strcmp(a, ".gif") == 0;
}

static Image ext_load_gif_memory(const unsigned char *data, int dataSize, int *frames)
{
    Image image;
    memset(&image, 0, sizeof(image));
    if (frames) *frames = 0;
    if (!data || dataSize <= 0) return image;
    int comp = 0;
    int *delays = NULL;
    int w = 0, h = 0, z = 0;
    unsigned char *px = stbi_load_gif_from_memory(data, dataSize, &delays, &w, &h, &z, &comp, 4);
    free(delays);
    if (!px || w <= 0 || h <= 0 || z <= 0) {
        if (px) stbi_image_free(px);
        return image;
    }
    image.data = px;
    image.width = w;
    image.height = h;
    image.mipmaps = 1;
    image.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    if (frames) *frames = z;
    return image;
}

Image LoadImageAnimFromMemory(const char *fileType, const unsigned char *fileData, int dataSize,
                              int *frames)
{
    Image image;
    memset(&image, 0, sizeof(image));
    if (!fileType || !fileData || dataSize <= 0) {
        if (frames) *frames = 0;
        return image;
    }
    if (ext_is_gif(fileType)) {
        return ext_load_gif_memory(fileData, dataSize, frames);
    }
    image = LoadImageFromMemory(fileType, fileData, dataSize);
    if (frames) *frames = 1;
    return image;
}

Image LoadImageAnim(const char *fileName, int *frames)
{
    Image image;
    memset(&image, 0, sizeof(image));
    if (!fileName) {
        if (frames) *frames = 0;
        return image;
    }
    const char *dot = strrchr(fileName, '.');
    if (dot && ext_is_gif(dot)) {
        if (!LoadFileData || !UnloadFileData) return image;
        int dataSize = 0;
        unsigned char *fileData = LoadFileData(fileName, &dataSize);
        if (!fileData || dataSize <= 0) {
            if (fileData) UnloadFileData(fileData);
            if (frames) *frames = 0;
            return image;
        }
        image = ext_load_gif_memory(fileData, dataSize, frames);
        UnloadFileData(fileData);
        return image;
    }
    image = LoadImage(fileName);
    if (frames) *frames = 1;
    return image;
}

/* ---- image filters ---- */

void ImageBlurGaussian(Image *image, int blurSize)
{
    if (!image || !image->data || image->width <= 0 || image->height <= 0) return;
    if (blurSize < 1) return;
    int maxbs = image->width < image->height ? image->width : image->height;
    if (blurSize > maxbs) blurSize = maxbs;
    if (blurSize < 1) return;

    ImageAlphaPremultiply(image);
    Color *pixels = LoadImageColors(*image);
    if (!pixels) return;
    int count = image->width * image->height;
    float *c1 = (float *)calloc((size_t)count * 4u, sizeof(float));
    float *c2 = (float *)calloc((size_t)count * 4u, sizeof(float));
    if (!c1 || !c2) {
        free(c1);
        free(c2);
        UnloadImageColors(pixels);
        return;
    }
    for (int i = 0; i < count; i++) {
        c1[i * 4 + 0] = pixels[i].r;
        c1[i * 4 + 1] = pixels[i].g;
        c1[i * 4 + 2] = pixels[i].b;
        c1[i * 4 + 3] = pixels[i].a;
    }
    int bs = blurSize;
    for (int j = 0; j < 3; j++) {
        for (int row = 0; row < image->height; row++) {
            float avgR = 0, avgG = 0, avgB = 0, avgA = 0;
            int convolutionSize = bs;
            for (int i = 0; i < bs; i++) {
                const float *p = &c1[(row * image->width + i) * 4];
                avgR += p[0]; avgG += p[1]; avgB += p[2]; avgA += p[3];
            }
            for (int x = 0; x < image->width; x++) {
                if (x - bs - 1 >= 0) {
                    const float *p = &c1[(row * image->width + x - bs - 1) * 4];
                    avgR -= p[0]; avgG -= p[1]; avgB -= p[2]; avgA -= p[3];
                    convolutionSize--;
                }
                if (x + bs < image->width) {
                    const float *p = &c1[(row * image->width + x + bs) * 4];
                    avgR += p[0]; avgG += p[1]; avgB += p[2]; avgA += p[3];
                    convolutionSize++;
                }
                float *o = &c2[(row * image->width + x) * 4];
                o[0] = avgR / (float)convolutionSize;
                o[1] = avgG / (float)convolutionSize;
                o[2] = avgB / (float)convolutionSize;
                o[3] = avgA / (float)convolutionSize;
            }
        }
        for (int col = 0; col < image->width; col++) {
            float avgR = 0, avgG = 0, avgB = 0, avgA = 0;
            int convolutionSize = bs;
            for (int i = 0; i < bs; i++) {
                const float *p = &c2[(i * image->width + col) * 4];
                avgR += p[0]; avgG += p[1]; avgB += p[2]; avgA += p[3];
            }
            for (int y = 0; y < image->height; y++) {
                if (y - bs - 1 >= 0) {
                    const float *p = &c2[((y - bs - 1) * image->width + col) * 4];
                    avgR -= p[0]; avgG -= p[1]; avgB -= p[2]; avgA -= p[3];
                    convolutionSize--;
                }
                if (y + bs < image->height) {
                    const float *p = &c2[((y + bs) * image->width + col) * 4];
                    avgR += p[0]; avgG += p[1]; avgB += p[2]; avgA += p[3];
                    convolutionSize++;
                }
                float *o = &c1[(y * image->width + col) * 4];
                o[0] = avgR / (float)convolutionSize;
                o[1] = avgG / (float)convolutionSize;
                o[2] = avgB / (float)convolutionSize;
                o[3] = avgA / (float)convolutionSize;
            }
        }
    }
    for (int i = 0; i < count; i++) {
        float a = c1[i * 4 + 3];
        if (a <= 0.0f) {
            pixels[i] = (Color){ 0, 0, 0, 0 };
        } else {
            float af = a / 255.0f;
            float r = c1[i * 4 + 0] / af;
            float g = c1[i * 4 + 1] / af;
            float b = c1[i * 4 + 2] / af;
            if (r > 255.0f) r = 255.0f;
            if (g > 255.0f) g = 255.0f;
            if (b > 255.0f) b = 255.0f;
            pixels[i].r = (unsigned char)r;
            pixels[i].g = (unsigned char)g;
            pixels[i].b = (unsigned char)b;
            pixels[i].a = (unsigned char)a;
        }
    }
    free(c1);
    free(c2);
    int format = image->format;
    free(image->data);
    image->data = pixels;
    image->format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    ImageFormat(image, format);
}

void ImageKernelConvolution(Image *image, const float *kernel, int kernelSize)
{
    if (!image || !image->data || image->width <= 0 || image->height <= 0 || !kernel) return;
    if (kernelSize <= 0) return;
    int kernelWidth = (int)sqrtf((float)kernelSize);
    if (kernelWidth * kernelWidth != kernelSize) {
        ext_log(LOG_WARNING, "IMAGE: Convolution kernel must be square to be applied");
        return;
    }
    Color *pixels = LoadImageColors(*image);
    if (!pixels) return;
    int count = image->width * image->height;
    Color *result = (Color *)calloc((size_t)count, sizeof(Color));
    if (!result) {
        UnloadImageColors(pixels);
        return;
    }
    int startRange, endRange;
    if (kernelWidth % 2 == 0) {
        startRange = -kernelWidth / 2;
        endRange = kernelWidth / 2;
    } else {
        startRange = -kernelWidth / 2;
        endRange = kernelWidth / 2 + 1;
    }
    for (int row = 0; row < image->height; row++) {
        for (int col = 0; col < image->width; col++) {
            float rRes = 0, gRes = 0, bRes = 0, aRes = 0;
            for (int xk = startRange; xk < endRange; xk++) {
                int r = row + xk;
                if (r < 0) r = 0;
                if (r > image->height - 1) r = image->height - 1;
                for (int yk = startRange; yk < endRange; yk++) {
                    int c = col + yk;
                    if (c < 0) c = 0;
                    if (c > image->width - 1) c = image->width - 1;
                    int xkabs = xk + kernelWidth / 2;
                    int ykabs = yk + kernelWidth / 2;
                    int idx = image->width * r + c;
                    float k = kernel[kernelWidth * xkabs + ykabs];
                    rRes += ((float)pixels[idx].r) / 255.0f * k;
                    gRes += ((float)pixels[idx].g) / 255.0f * k;
                    bRes += ((float)pixels[idx].b) / 255.0f * k;
                    aRes += ((float)pixels[idx].a) / 255.0f * k;
                }
            }
            if (rRes < 0) rRes = 0;
            if (gRes < 0) gRes = 0;
            if (bRes < 0) bRes = 0;
            if (aRes < 0) aRes = 0;
            if (rRes > 1) rRes = 1;
            if (gRes > 1) gRes = 1;
            if (bRes > 1) bRes = 1;
            if (aRes > 1) aRes = 1;
            result[image->width * row + col].r = (unsigned char)(rRes * 255.0f);
            result[image->width * row + col].g = (unsigned char)(gRes * 255.0f);
            result[image->width * row + col].b = (unsigned char)(bRes * 255.0f);
            result[image->width * row + col].a = (unsigned char)(aRes * 255.0f);
        }
    }
    int format = image->format;
    free(image->data);
    UnloadImageColors(pixels);
    image->data = result;
    image->format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    ImageFormat(image, format);
}

static unsigned char dith_min(int v)
{
    return (unsigned char)(v > 0xff ? 0xff : v);
}

void ImageDither(Image *image, int rBpp, int gBpp, int bBpp, int aBpp)
{
    if (!image || !image->data || image->width <= 0 || image->height <= 0) return;
    if (image->format >= PIXELFORMAT_COMPRESSED_DXT1_RGB) {
        ext_log(LOG_WARNING, "IMAGE: Compressed data formats can not be dithered");
        return;
    }
    if (rBpp + gBpp + bBpp + aBpp > 16) {
        ext_log(LOG_WARNING, "IMAGE: Unsupported dithering bpps (%ibpp)", rBpp + gBpp + bBpp + aBpp);
        return;
    }
    int newfmt = 0;
    if (rBpp == 5 && gBpp == 6 && bBpp == 5 && aBpp == 0) newfmt = PIXELFORMAT_UNCOMPRESSED_R5G6B5;
    else if (rBpp == 5 && gBpp == 5 && bBpp == 5 && aBpp == 1) newfmt = PIXELFORMAT_UNCOMPRESSED_R5G5B5A1;
    else if (rBpp == 4 && gBpp == 4 && bBpp == 4 && aBpp == 4) newfmt = PIXELFORMAT_UNCOMPRESSED_R4G4B4A4;
    if (newfmt == 0) {
        ext_log(LOG_WARNING, "IMAGE: Unsupported dithered format R%iG%iB%iA%i", rBpp, gBpp, bBpp, aBpp);
        return;
    }
    Color *pixels = LoadImageColors(*image);
    if (!pixels) return;
    int w = image->width, h = image->height;
    unsigned short *out = (unsigned short *)calloc((size_t)w * (size_t)h, sizeof(unsigned short));
    if (!out) {
        UnloadImageColors(pixels);
        return;
    }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            Color old = pixels[y * w + x];
            Color nw;
            nw.r = (unsigned char)(old.r >> (8 - rBpp));
            nw.g = (unsigned char)(old.g >> (8 - gBpp));
            nw.b = (unsigned char)(old.b >> (8 - bBpp));
            nw.a = (unsigned char)(aBpp > 0 ? (old.a >> (8 - aBpp)) : 0);
            int rErr = (int)old.r - (int)(nw.r << (8 - rBpp));
            int gErr = (int)old.g - (int)(nw.g << (8 - gBpp));
            int bErr = (int)old.b - (int)(nw.b << (8 - bBpp));
            pixels[y * w + x] = nw;
            if (x < w - 1) {
                Color *p = &pixels[y * w + x + 1];
                p->r = dith_min((int)p->r + (int)((float)rErr * 7.0f / 16.0f));
                p->g = dith_min((int)p->g + (int)((float)gErr * 7.0f / 16.0f));
                p->b = dith_min((int)p->b + (int)((float)bErr * 7.0f / 16.0f));
            }
            if (x > 0 && y < h - 1) {
                Color *p = &pixels[(y + 1) * w + x - 1];
                p->r = dith_min((int)p->r + (int)((float)rErr * 3.0f / 16.0f));
                p->g = dith_min((int)p->g + (int)((float)gErr * 3.0f / 16.0f));
                p->b = dith_min((int)p->b + (int)((float)bErr * 3.0f / 16.0f));
            }
            if (y < h - 1) {
                Color *p = &pixels[(y + 1) * w + x];
                p->r = dith_min((int)p->r + (int)((float)rErr * 5.0f / 16.0f));
                p->g = dith_min((int)p->g + (int)((float)gErr * 5.0f / 16.0f));
                p->b = dith_min((int)p->b + (int)((float)bErr * 5.0f / 16.0f));
            }
            if (x < w - 1 && y < h - 1) {
                Color *p = &pixels[(y + 1) * w + x + 1];
                p->r = dith_min((int)p->r + (int)((float)rErr * 1.0f / 16.0f));
                p->g = dith_min((int)p->g + (int)((float)gErr * 1.0f / 16.0f));
                p->b = dith_min((int)p->b + (int)((float)bErr * 1.0f / 16.0f));
            }
            unsigned short rP = (unsigned short)nw.r;
            unsigned short gP = (unsigned short)nw.g;
            unsigned short bP = (unsigned short)nw.b;
            unsigned short aP = (unsigned short)nw.a;
            out[y * w + x] = (unsigned short)((rP << (gBpp + bBpp + aBpp)) |
                                              (gP << (bBpp + aBpp)) |
                                              (bP << aBpp) | aP);
        }
    }
    UnloadImageColors(pixels);
    free(image->data);
    image->data = out;
    image->format = newfmt;
    image->mipmaps = 1;
}

/* ---- ExportImageAsCode ---- */

bool ExportImageAsCode(Image image, const char *fileName)
{
    if (!image.data || image.width <= 0 || image.height <= 0 || !fileName) return false;
    int dataSize = GetPixelDataSize(image.width, image.height, image.format);
    if (dataSize <= 0) return false;
    char varFileName[256];
    const char *base = GetFileNameWithoutExt ? GetFileNameWithoutExt(fileName) : fileName;
    if (!base) base = "IMAGE";
    snprintf(varFileName, sizeof(varFileName), "%s", base);
    for (int i = 0; varFileName[i]; i++) {
        if (varFileName[i] == '/' || varFileName[i] == '\\') {
            memmove(varFileName, varFileName + i + 1, strlen(varFileName + i + 1) + 1);
            i = -1;
            continue;
        }
        if (varFileName[i] >= 'a' && varFileName[i] <= 'z')
            varFileName[i] = (char)(varFileName[i] - 'a' + 'A');
    }
    size_t cap = (size_t)dataSize * 6u + 4096u;
    char *txtData = (char *)calloc(cap, 1);
    if (!txtData) return false;
    size_t off = 0;
    off += (size_t)snprintf(txtData + off, cap - off,
        "////////////////////////////////////////////////////////////////////////////////////////\n"
        "//                                                                                    //\n"
        "// ImageAsCode exporter v1.0 - Image pixel data exported as an array of bytes         //\n"
        "//                                                                                    //\n"
        "////////////////////////////////////////////////////////////////////////////////////////\n\n");
    off += (size_t)snprintf(txtData + off, cap - off,
        "// Image data information\n"
        "#define %s_WIDTH    %i\n"
        "#define %s_HEIGHT   %i\n"
        "#define %s_FORMAT   %i          // raylib internal pixel format\n\n",
        varFileName, image.width, varFileName, image.height, varFileName, image.format);
    off += (size_t)snprintf(txtData + off, cap - off,
        "static unsigned char %s_DATA[%i] = { ", varFileName, dataSize);
    for (int i = 0; i < dataSize; i++) {
        if (off + 8 >= cap) break;
        if ((i % 20) == 0 && i > 0) off += (size_t)snprintf(txtData + off, cap - off, "\n");
        off += (size_t)snprintf(txtData + off, cap - off, "0x%x%s",
                                ((const unsigned char *)image.data)[i],
                                (i == dataSize - 1) ? " };\n" : ", ");
    }
    if (dataSize == 0) off += (size_t)snprintf(txtData + off, cap - off, "};\n");
    bool result = SaveFileText ? SaveFileText(fileName, txtData) : false;
    free(txtData);
    if (result) ext_log(LOG_INFO, "FILEIO: [%s] Image as code exported successfully", fileName);
    else ext_log(LOG_WARNING, "FILEIO: [%s] Failed to export image as code", fileName);
    return result;
}
