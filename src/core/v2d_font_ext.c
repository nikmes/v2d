#include "raylib.h"
#include "v2d_error.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stb_truetype.h"
#include "stb_rect_pack.h"

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));
extern bool SaveFileText(const char *fileName, const char *text) __attribute__((weak));
extern const char *GetFileNameWithoutExt(const char *filePath) __attribute__((weak));
extern char *TextToPascal(const char *text) __attribute__((weak));

static void fext_log(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

static int fext_is_space(int cp)
{
    switch (cp) {
    case 0x20: case 0xA0: case 0x1680: case 0x2000: case 0x2001: case 0x2002:
    case 0x2003: case 0x2004: case 0x2005: case 0x2006: case 0x2007: case 0x2008:
    case 0x2009: case 0x200A: case 0x202F: case 0x205F: case 0x3000:
        return 1;
    default:
        return 0;
    }
}

GlyphInfo *LoadFontData(const unsigned char *fileData, int dataSize, int fontSize,
                        const int *codepoints, int codepointCount, int type, int *glyphCount)
{
    if (glyphCount) *glyphCount = 0;
    if (!fileData || dataSize <= 0 || fontSize <= 0) {
        fext_log(LOG_WARNING, "FONT: LoadFontData: invalid arguments");
        return NULL;
    }
    stbtt_fontinfo info;
    memset(&info, 0, sizeof(info));
    if (!stbtt_InitFont(&info, fileData, 0)) {
        fext_log(LOG_WARNING, "FONT: LoadFontData: failed to process TTF data");
        return NULL;
    }
    float scale = stbtt_ScaleForPixelHeight(&info, (float)fontSize);
    int ascent = 0, descent = 0, line_gap = 0;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &line_gap);

    int count = codepointCount > 0 ? codepointCount : 95;
    int *req = (int *)codepoints;
    int generated = 0;
    if (!req) {
        req = (int *)malloc((size_t)count * sizeof(int));
        if (!req) return NULL;
        for (int i = 0; i < count; i++) req[i] = i + 32;
        generated = 1;
    }

    int found = 0;
    for (int i = 0; i < count; i++) {
        if (stbtt_FindGlyphIndex(&info, req[i]) > 0) found++;
    }
    if (found <= 0) {
        if (generated) free(req);
        fext_log(LOG_WARNING, "FONT: LoadFontData: no requested glyphs found");
        return NULL;
    }

    GlyphInfo *glyphs = (GlyphInfo *)calloc((size_t)found, sizeof(GlyphInfo));
    if (!glyphs) {
        if (generated) free(req);
        return NULL;
    }
    int k = 0;
    for (int i = 0; i < count; i++) {
        int cp = req[i];
        if (stbtt_FindGlyphIndex(&info, cp) <= 0) continue;
        GlyphInfo *g = &glyphs[k];
        g->value = cp;
        int w = 0, h = 0, xoff = 0, yoff = 0;
        if (type == FONT_SDF) {
            if (cp != 32) {
                g->image.data = stbtt_GetCodepointSDF(&info, scale, cp, 4, 128, 64.0f,
                                                      &w, &h, &xoff, &yoff);
            }
            g->offsetX = xoff;
            g->offsetY = yoff;
        } else {
            g->image.data = stbtt_GetCodepointBitmap(&info, scale, scale, cp,
                                                     &w, &h, &xoff, &yoff);
            g->offsetX = xoff;
            g->offsetY = yoff;
        }
        if (g->image.data) {
            int adv = 0;
            stbtt_GetCodepointHMetrics(&info, cp, &adv, NULL);
            g->advanceX = (int)((float)adv * scale);
            if (type != FONT_SDF) g->offsetY += (int)((float)ascent * scale);
            g->image.width = w;
            g->image.height = h;
            g->image.mipmaps = 1;
            g->image.format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE;
            if (type == FONT_BITMAP) {
                unsigned char *px = (unsigned char *)g->image.data;
                for (int p = 0; p < w * h; p++) px[p] = px[p] < 80 ? 0 : 255;
            }
        }
        if (fext_is_space(cp)) {
            if (g->image.data) {
                free(g->image.data);
                g->image.data = NULL;
            }
            int adv = 0;
            stbtt_GetCodepointHMetrics(&info, cp, &adv, NULL);
            g->advanceX = (int)((float)adv * scale);
            g->offsetX = 0;
            g->offsetY = 0;
            if (g->advanceX > 0) {
                g->image.data = calloc((size_t)g->advanceX * (size_t)fontSize, 1);
                g->image.width = g->advanceX;
                g->image.height = fontSize;
            } else {
                g->advanceX = 0;
                g->image.width = 0;
                g->image.height = 0;
            }
            g->image.mipmaps = 1;
            g->image.format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE;
        }
        k++;
    }
    if (generated) free(req);
    if (glyphCount) *glyphCount = k;
    if (k < count) {
        fext_log(LOG_INFO, "FONT: LoadFontData: found %d/%d glyphs", k, count);
    }
    return glyphs;
}

void UnloadFontData(GlyphInfo *glyphs, int glyphCount)
{
    if (!glyphs) return;
    for (int i = 0; i < glyphCount; i++) {
        if (glyphs[i].image.data) free(glyphs[i].image.data);
    }
    free(glyphs);
}

Image GenImageFontAtlas(const GlyphInfo *glyphs, Rectangle **glyphRecs, int glyphCount,
                        int fontSize, int padding, int packMethod)
{
    Image imAtlas;
    memset(&imAtlas, 0, sizeof(imAtlas));
    if (glyphRecs) *glyphRecs = NULL;
    if (!glyphs) {
        fext_log(LOG_WARNING, "FONT: GenImageFontAtlas: invalid glyphs");
        return imAtlas;
    }
    glyphCount = glyphCount > 0 ? glyphCount : 95;
    Rectangle *recs = (Rectangle *)calloc((size_t)glyphCount, sizeof(Rectangle));
    if (!recs) return imAtlas;

    int totalWidth = 0;
    for (int i = 0; i < glyphCount; i++) {
        totalWidth += glyphs[i].image.width + 2 * padding;
    }
    int paddedFontSize = fontSize + 2 * padding;
    float totalArea = (float)totalWidth * (float)paddedFontSize * 1.2f;
    float imageMinSize = sqrtf(totalArea);
    int imageSize = (int)powf(2.0f, ceilf(logf(imageMinSize > 1.0f ? imageMinSize : 1.0f) / logf(2.0f)));
    if (imageSize < 1) imageSize = 1;
    if (totalArea < ((float)(imageSize * imageSize) / 2.0f)) {
        imAtlas.width = imageSize;
        imAtlas.height = imageSize / 2;
    } else {
        imAtlas.width = imageSize;
        imAtlas.height = imageSize;
    }
    if (imAtlas.height < 1) imAtlas.height = 1;
    int atlasDataSize = imAtlas.width * imAtlas.height;
    unsigned char *gray = (unsigned char *)calloc((size_t)atlasDataSize, 1);
    if (!gray) {
        free(recs);
        return imAtlas;
    }
    imAtlas.format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE;
    imAtlas.mipmaps = 1;

    if (packMethod == 0) {
        int offsetX = padding;
        int offsetY = padding;
        for (int i = 0; i < glyphCount; i++) {
            int gw = glyphs[i].image.width;
            int gh = glyphs[i].image.height;
            if (offsetX >= (imAtlas.width - gw - 2 * padding)) {
                offsetX = padding;
                offsetY += (fontSize + 2 * padding);
                if (offsetY > (imAtlas.height - fontSize - padding)) {
                    int newH = imAtlas.height * 2;
                    unsigned char *n = (unsigned char *)calloc((size_t)imAtlas.width * (size_t)newH, 1);
                    if (!n) break;
                    memcpy(n, gray, (size_t)atlasDataSize);
                    free(gray);
                    gray = n;
                    imAtlas.height = newH;
                    atlasDataSize = imAtlas.width * newH;
                }
            }
            if (glyphs[i].image.data && gw > 0 && gh > 0) {
                for (int y = 0; y < gh; y++) {
                    int dy = offsetY + y;
                    if (dy < 0 || dy >= imAtlas.height) continue;
                    for (int x = 0; x < gw; x++) {
                        int dx = offsetX + x;
                        if (dx < 0 || dx >= imAtlas.width) continue;
                        gray[(size_t)dy * (size_t)imAtlas.width + (size_t)dx] =
                            ((const unsigned char *)glyphs[i].image.data)[(size_t)y * (size_t)gw + (size_t)x];
                    }
                }
            }
            recs[i].x = (float)offsetX;
            recs[i].y = (float)offsetY;
            recs[i].width = (float)gw;
            recs[i].height = (float)gh;
            offsetX += gw + 2 * padding;
        }
    } else {
        stbrp_context *context = (stbrp_context *)calloc(1, sizeof(stbrp_context));
        stbrp_node *nodes = (stbrp_node *)calloc((size_t)glyphCount, sizeof(stbrp_node));
        stbrp_rect *rects = (stbrp_rect *)calloc((size_t)glyphCount, sizeof(stbrp_rect));
        if (context && nodes && rects) {
            stbrp_init_target(context, imAtlas.width, imAtlas.height, nodes, glyphCount);
            for (int i = 0; i < glyphCount; i++) {
                rects[i].id = i;
                rects[i].w = glyphs[i].image.width + 2 * padding;
                rects[i].h = glyphs[i].image.height + 2 * padding;
            }
            stbrp_pack_rects(context, rects, glyphCount);
            for (int i = 0; i < glyphCount; i++) {
                int gw = glyphs[i].image.width;
                int gh = glyphs[i].image.height;
                recs[i].x = (float)(rects[i].x + padding);
                recs[i].y = (float)(rects[i].y + padding);
                recs[i].width = (float)gw;
                recs[i].height = (float)gh;
                if (!rects[i].was_packed) {
                    fext_log(LOG_WARNING, "FONT: Failed to package glyph (0x%02x)", glyphs[i].value);
                    continue;
                }
                if (!glyphs[i].image.data || gw <= 0 || gh <= 0) continue;
                for (int y = 0; y < gh; y++) {
                    int dy = rects[i].y + padding + y;
                    if (dy < 0 || dy >= imAtlas.height) continue;
                    for (int x = 0; x < gw; x++) {
                        int dx = rects[i].x + padding + x;
                        if (dx < 0 || dx >= imAtlas.width) continue;
                        gray[(size_t)dy * (size_t)imAtlas.width + (size_t)dx] =
                            ((const unsigned char *)glyphs[i].image.data)[(size_t)y * (size_t)gw + (size_t)x];
                    }
                }
            }
        }
        free(context);
        free(nodes);
        free(rects);
    }

    if (imAtlas.width >= 3 && imAtlas.height >= 3) {
        for (int i = 0; i < 3; i++) {
            size_t base = (size_t)(imAtlas.height - 1 - i) * (size_t)imAtlas.width +
                          (size_t)(imAtlas.width - 3);
            gray[base + 0] = 255;
            gray[base + 1] = 255;
            gray[base + 2] = 255;
        }
    }

    int pixels = imAtlas.width * imAtlas.height;
    unsigned char *ga = (unsigned char *)malloc((size_t)pixels * 2u);
    if (!ga) {
        free(gray);
        free(recs);
        return imAtlas;
    }
    for (int i = 0; i < pixels; i++) {
        ga[i * 2] = 255;
        ga[i * 2 + 1] = gray[i];
    }
    free(gray);
    imAtlas.data = ga;
    imAtlas.format = PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA;
    if (glyphRecs) *glyphRecs = recs;
    else free(recs);
    return imAtlas;
}

/* ---- ExportFontAsCode (uncompressed GRAYSCALE atlas) ---- */

typedef struct {
    char *buf;
    size_t cap;
    size_t len;
} CodeBuf;

static void cb_append(CodeBuf *cb, const char *fmt, ...)
{
    if (cb->len + 1 >= cb->cap) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(cb->buf + cb->len, cb->cap - cb->len, fmt, ap);
    va_end(ap);
    if (n > 0) {
        cb->len += (size_t)n;
        if (cb->len >= cb->cap) cb->len = cb->cap - 1;
    }
}

static void sanitize_code_name(const char *in, char *out, size_t cap)
{
    size_t n = 0;
    if (!in) in = "";
    for (size_t i = 0; in[i] && n + 1 < cap; i++) {
        unsigned char c = (unsigned char)in[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')
            out[n++] = (char)c;
    }
    out[n] = '\0';
    if (n == 0 && cap > 1) snprintf(out, cap, "Font");
}

bool ExportFontAsCode(Font font, const char *fileName)
{
    if (!fileName || !SaveFileText || !font.recs || !font.glyphs || font.glyphCount <= 0) {
        fext_log(LOG_WARNING, "FONT: ExportFontAsCode: invalid font or file");
        return false;
    }
    int w = font.texture.width > 0 ? font.texture.width : 1;
    int h = font.texture.height > 0 ? font.texture.height : 1;
    size_t pixels = (size_t)w * (size_t)h;
    unsigned char *atlas = (unsigned char *)calloc(pixels, 1);
    if (!atlas) return false;
    for (int i = 0; i < font.glyphCount; i++) {
        const GlyphInfo *g = &font.glyphs[i];
        if (!g->image.data || g->image.width <= 0 || g->image.height <= 0) continue;
        int gw = g->image.width, gh = g->image.height;
        int rx = (int)font.recs[i].x, ry = (int)font.recs[i].y;
        int cpp = GetPixelDataSize(1, 1, g->image.format);
        if (cpp <= 0) continue;
        for (int y = 0; y < gh; y++) {
            int dy = ry + y;
            if (dy < 0 || dy >= h) continue;
            for (int x = 0; x < gw; x++) {
                int dx = rx + x;
                if (dx < 0 || dx >= w) continue;
                const unsigned char *p = (const unsigned char *)g->image.data +
                                         ((size_t)y * (size_t)gw + (size_t)x) * (size_t)cpp;
                unsigned char v = (g->image.format == PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA)
                                      ? p[1] : p[0];
                atlas[(size_t)dy * (size_t)w + (size_t)dx] = v;
            }
        }
    }

    const char *base = GetFileNameWithoutExt ? GetFileNameWithoutExt(fileName) : fileName;
    if (!base) base = "font";
    char name[128];
    if (TextToPascal) {
        const char *p = TextToPascal(base);
        sanitize_code_name(p, name, sizeof(name));
    } else {
        char tmp[128];
        size_t j = 0;
        for (size_t i = 0; base[i] && j + 1 < sizeof(tmp); i++) {
            char c = base[i];
            if (c == '/' || c == '\\') { j = 0; continue; }
            if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
            tmp[j++] = c;
        }
        tmp[j] = '\0';
        sanitize_code_name(tmp, name, sizeof(name));
    }
    if (name[0] == '\0') snprintf(name, sizeof(name), "Font");

    size_t cap = pixels * 6u + (size_t)font.glyphCount * 160u + 8192u;
    CodeBuf cb;
    cb.buf = (char *)malloc(cap);
    cb.cap = cap;
    cb.len = 0;
    if (!cb.buf) {
        free(atlas);
        return false;
    }
    cb_append(&cb, "////////////////////////////////////////////////////////////////////////////////////////\n");
    cb_append(&cb, "// FontAsCode exporter v1.0 - Font data exported as an array of bytes\n");
    cb_append(&cb, "//\n");
    cb_append(&cb, "// NOTE: v2d export uses an uncompressed GRAYSCALE (A8 coverage) atlas.\n\n");
    cb_append(&cb, "// Font image pixels data (GRAYSCALE coverage)\n");
    cb_append(&cb, "static unsigned char fontImageData_%s[%i] = {\n", name, (int)pixels);
    for (size_t i = 0; i < pixels; i++) {
        cb_append(&cb, "0x%02x%s", atlas[i], ((i + 1) % 20 == 0) ? ",\n" : ", ");
    }
    cb_append(&cb, "\n};\n\n");
    free(atlas);
    cb_append(&cb, "// Font characters rectangles data\n");
    cb_append(&cb, "static Rectangle fontRecs_%s[%i] = {\n", name, font.glyphCount);
    for (int i = 0; i < font.glyphCount; i++) {
        cb_append(&cb, "    { %.0f, %.0f, %.0f, %.0f },\n", font.recs[i].x, font.recs[i].y,
                  font.recs[i].width, font.recs[i].height);
    }
    cb_append(&cb, "};\n\n");
    cb_append(&cb, "// Font glyphs info data\n");
    cb_append(&cb, "static GlyphInfo fontGlyphs_%s[%i] = {\n", name, font.glyphCount);
    for (int i = 0; i < font.glyphCount; i++) {
        cb_append(&cb, "    { %i, %i, %i, %i, { 0 }},\n", font.glyphs[i].value,
                  font.glyphs[i].offsetX, font.glyphs[i].offsetY, font.glyphs[i].advanceX);
    }
    cb_append(&cb, "};\n\n");
    cb_append(&cb, "static Font LoadFont_%s(void)\n{\n", name);
    cb_append(&cb, "    Font font = { 0 };\n\n");
    cb_append(&cb, "    font.baseSize = %i;\n", font.baseSize);
    cb_append(&cb, "    font.glyphCount = %i;\n", font.glyphCount);
    cb_append(&cb, "    font.glyphPadding = %i;\n\n", font.glyphPadding);
    cb_append(&cb, "    Image imFont = { fontImageData_%s, %i, %i, 1, %i };\n", name, w, h,
              PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
    cb_append(&cb, "    font.texture = LoadTextureFromImage(imFont);\n");
    cb_append(&cb, "    font.recs = fontRecs_%s;\n", name);
    cb_append(&cb, "    font.glyphs = fontGlyphs_%s;\n", name);
    cb_append(&cb, "    return font;\n}\n");

    bool ok = SaveFileText(fileName, cb.buf);
    free(cb.buf);
    if (ok) fext_log(LOG_INFO, "FONT: [%s] font as code exported successfully", fileName);
    else fext_log(LOG_WARNING, "FONT: [%s] failed to export font as code", fileName);
    return ok;
}
