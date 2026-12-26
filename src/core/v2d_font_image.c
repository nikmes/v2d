#include "v2d_font.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));
extern Font GetFontDefault(void) __attribute__((weak));

static void fi_log(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

static Font fi_default_or_empty(void)
{
    if (GetFontDefault) {
        Font (*fn)(void) = GetFontDefault;
        return fn();
    }
    Font f;
    memset(&f, 0, sizeof(f));
    return f;
}

static int fi_next_pot(int v)
{
    int p = 1;
    while (p < v && p < 0x40000000) p <<= 1;
    return p;
}

static int color_is_key(Color a, Color b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

Font LoadFontFromImage(Image image, Color key, int firstChar)
{
    if (!image.data || image.width <= 0 || image.height <= 0) {
        fi_log(LOG_WARNING, "FONT: LoadFontFromImage: invalid image");
        return fi_default_or_empty();
    }
    if (!v2d__font_has_tex_ops()) {
        fi_log(LOG_WARNING, "FONT: LoadFontFromImage: no texture provider (InitWindow first)");
        return fi_default_or_empty();
    }
    Color *pixels = LoadImageColors(image);
    if (!pixels) return fi_default_or_empty();

    int w = image.width, h = image.height;
    int charSpacing = 0, lineSpacing = 0;
    int found = 0;
    for (int y = 0; y < h && !found; y++) {
        for (int x = 0; x < w; x++) {
            if (!color_is_key(pixels[y * w + x], key)) {
                charSpacing = x;
                lineSpacing = y;
                found = 1;
                break;
            }
        }
    }
    if (!found || charSpacing == 0 || lineSpacing == 0) {
        UnloadImageColors(pixels);
        fi_log(LOG_WARNING, "FONT: LoadFontFromImage: key color layout not found");
        return fi_default_or_empty();
    }
    int charHeight = 0;
    while ((lineSpacing + charHeight) < h &&
           !color_is_key(pixels[(lineSpacing + charHeight) * w + charSpacing], key)) {
        charHeight++;
    }
    if (charHeight <= 0) {
        UnloadImageColors(pixels);
        return fi_default_or_empty();
    }

    int values[256];
    Rectangle recs[256];
    int index = 0;
    int lineToRead = 0;
    while ((lineSpacing + lineToRead * (charHeight + lineSpacing)) < h && index < 256) {
        int row_y = lineSpacing + lineToRead * (charHeight + lineSpacing);
        int xPosToRead = charSpacing;
        while (xPosToRead < w && index < 256 &&
               !color_is_key(pixels[row_y * w + xPosToRead], key)) {
            int charWidth = 0;
            while ((xPosToRead + charWidth) < w &&
                   !color_is_key(pixels[row_y * w + xPosToRead + charWidth], key)) {
                charWidth++;
            }
            if (charWidth <= 0) break;
            values[index] = firstChar + index;
            recs[index].x = (float)xPosToRead;
            recs[index].y = (float)row_y;
            recs[index].width = (float)charWidth;
            recs[index].height = (float)charHeight;
            index++;
            xPosToRead += charWidth + charSpacing;
        }
        lineToRead++;
    }
    if (index <= 0) {
        UnloadImageColors(pixels);
        return fi_default_or_empty();
    }

    int has_alpha = 0;
    for (int i = 0; i < w * h; i++) {
        if (!color_is_key(pixels[i], key) && pixels[i].a < 255) { has_alpha = 1; break; }
    }
    int pw = fi_next_pot(w > h ? w : h);
    if (pw < 1) pw = 1;
    uint8_t *page = (uint8_t *)calloc((size_t)pw * (size_t)pw, 1);
    if (!page) {
        UnloadImageColors(pixels);
        return fi_default_or_empty();
    }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            Color c = pixels[y * w + x];
            if (color_is_key(c, key)) continue;
            unsigned char cov;
            if (has_alpha) cov = c.a;
            else {
                unsigned char m = c.r > c.g ? c.r : c.g;
                cov = c.b > m ? c.b : m;
            }
            page[(size_t)y * (size_t)pw + (size_t)x] = cov;
        }
    }
    UnloadImageColors(pixels);

    V2dFontData *fd = (V2dFontData *)calloc(1, sizeof(*fd));
    if (!fd) {
        free(page);
        return fi_default_or_empty();
    }
    fd->base_size = charHeight;
    fd->padding = 0;
    fd->page_size = pw;
    fd->page_count = 1;
    fd->glyph_count = index;
    fd->glyphs = (V2dGlyph *)calloc((size_t)index, sizeof(V2dGlyph));
    fd->pages = (uint8_t **)calloc(1, sizeof(uint8_t *));
    fd->page_handles = (uint32_t *)calloc(1, sizeof(uint32_t));
    if (!fd->glyphs || !fd->pages || !fd->page_handles) {
        free(page);
        v2d_font_free(fd);
        return fi_default_or_empty();
    }
    fd->pages[0] = page;
    for (int i = 0; i < index; i++) {
        V2dGlyph *g = &fd->glyphs[i];
        int rw = (int)recs[i].width, rh = (int)recs[i].height;
        g->value = values[i];
        g->advance = 0;
        g->offset_x = 0;
        g->offset_y = 0;
        g->width = rw;
        g->height = rh;
        g->page = 0;
        g->x = (int)recs[i].x;
        g->y = (int)recs[i].y;
        g->has_bitmap = 1;
        if (rw > 0 && rh > 0) {
            g->bitmap = (uint8_t *)malloc((size_t)rw * (size_t)rh);
            if (g->bitmap) {
                for (int y = 0; y < rh; y++) {
                    memcpy(g->bitmap + (size_t)y * (size_t)rw,
                           page + (size_t)(g->y + y) * (size_t)pw + (size_t)g->x, (size_t)rw);
                }
            }
        }
    }
    if (v2d__font_upload_default(fd) < 0) {
        fi_log(LOG_WARNING, "FONT: LoadFontFromImage: failed to upload atlas");
        v2d_font_free(fd);
        return fi_default_or_empty();
    }
    v2d_font_free_pages(fd);
    Font out;
    memset(&out, 0, sizeof(out));
    if (v2d__font_register(fd, 0, &out) < 0) {
        for (int i = 0; i < fd->page_count; i++) {
            if (fd->page_handles[i]) v2d__font_destroy_default_page(fd->page_handles[i]);
        }
        v2d_font_free(fd);
        return fi_default_or_empty();
    }
    fi_log(LOG_INFO, "FONT: [image] loaded successfully (%d pixel size | %d glyphs | 1 page)",
           fd->base_size, fd->glyph_count);
    return out;
}
