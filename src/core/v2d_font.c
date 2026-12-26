#include "v2d_font.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stb_truetype.h"
#include "stb_rect_pack.h"

/* Logging goes through the platform TraceLog when it exists (weak on the host). */
extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));
extern unsigned char *LoadFileData(const char *fileName, int *dataSize) __attribute__((weak));
extern void UnloadFileData(unsigned char *data) __attribute__((weak));
/* The default font provider is platform-supplied; a host binary that never touches
 * text (sprite-only tests) pulls this object for the page-handle query alone. */
extern Font GetFontDefault(void) __attribute__((weak));
extern bool SaveFileText(const char *fileName, const char *text) __attribute__((weak));
extern const char *GetFileNameWithoutExt(const char *filePath) __attribute__((weak));
extern char *TextToPascal(const char *text) __attribute__((weak));

static Font font_default_or_empty(void)
{
    if (GetFontDefault) {
        Font (*fn)(void) = GetFontDefault;
        return fn();
    }
    Font f;
    memset(&f, 0, sizeof(f));
    return f;
}

static void font_log(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

static int is_space_codepoint(int cp)
{
    switch (cp) {
    case 0x20:
    case 0xA0:
    case 0x1680:
    case 0x2000:
    case 0x2001:
    case 0x2002:
    case 0x2003:
    case 0x2004:
    case 0x2005:
    case 0x2006:
    case 0x2007:
    case 0x2008:
    case 0x2009:
    case 0x200A:
    case 0x202F:
    case 0x205F:
    case 0x3000:
        return 1;
    default:
        return 0;
    }
}

static uint8_t *page_new(V2dFontData *fd, int index)
{
    uint8_t *p = (uint8_t *)calloc((size_t)fd->page_size * (size_t)fd->page_size, 1u);
    if (!p) return NULL;
    fd->pages[index] = p;
    return p;
}

V2dFontData *v2d_font_build(const uint8_t *ttf, int ttf_size, int base_size,
                            const int *codepoints, int codepoint_count, int padding,
                            int page_size, int max_pages)
{
    if (!ttf || ttf_size <= 0 || base_size <= 0 || padding < 0 || page_size <= 0 ||
        max_pages <= 0) {
        font_log(LOG_WARNING, "FONT: invalid build parameters");
        return NULL;
    }
    if (!codepoints && codepoint_count <= 0) codepoint_count = 95;

    stbtt_fontinfo info;
    memset(&info, 0, sizeof(info));
    if (!stbtt_InitFont(&info, ttf, 0)) {
        font_log(LOG_WARNING, "FONT: Failed to process TTF font data");
        return NULL;
    }

    float scale = stbtt_ScaleForPixelHeight(&info, (float)base_size);
    int ascent = 0, descent = 0, line_gap = 0;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &line_gap);

    int found = 0;
    for (int i = 0; i < codepoint_count; i++) {
        int cp = codepoints ? codepoints[i] : (i + 32);
        if (stbtt_FindGlyphIndex(&info, cp) > 0) found++;
    }
    if (found <= 0) {
        font_log(LOG_WARNING, "FONT: no requested glyphs found in font");
        return NULL;
    }

    V2dFontData *fd = (V2dFontData *)calloc(1, sizeof(*fd));
    if (!fd) return NULL;
    fd->base_size = base_size;
    fd->padding = padding;
    fd->page_size = page_size;
    fd->page_count = 0;
    fd->glyph_count = found;
    fd->glyphs = (V2dGlyph *)calloc((size_t)found, sizeof(V2dGlyph));
    fd->pages = (uint8_t **)calloc((size_t)max_pages, sizeof(uint8_t *));
    fd->page_handles = (uint32_t *)calloc((size_t)max_pages, sizeof(uint32_t));
    if (!fd->glyphs || !fd->pages || !fd->page_handles) {
        v2d_font_free(fd);
        return NULL;
    }

    int shelf_x = 0;
    int shelf_y = 0;
    int shelf_h = 0;
    int overflow_logged = 0;
    int k = 0;

    for (int i = 0; i < codepoint_count; i++) {
        int cp = codepoints ? codepoints[i] : (i + 32);
        if (stbtt_FindGlyphIndex(&info, cp) <= 0) continue;

        V2dGlyph *g = &fd->glyphs[k++];
        g->value = cp;
        g->page = -1;

        int advance_width = 0;
        stbtt_GetCodepointHMetrics(&info, cp, &advance_width, NULL);
        g->advance = (int)((float)advance_width * scale);

        if (is_space_codepoint(cp)) {
            /* Same as raylib: whitespace has an advance only, no rasterized bitmap. */
            continue;
        }

        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetCodepointBitmapBox(&info, cp, scale, scale, &x0, &y0, &x1, &y1);
        int w = x1 - x0;
        int h = y1 - y0;
        g->offset_x = x0;
        g->offset_y = y0 + (int)((float)ascent * scale);
        if (w <= 0 || h <= 0) {
            continue;
        }
        g->width = w;
        g->height = h;

        int cw = w + 2 * padding;
        int ch = h + 2 * padding;
        if (cw > page_size || ch > page_size) {
            if (!overflow_logged) {
                overflow_logged = 1;
                font_log(LOG_WARNING, "FONT: glyph U+%04X (%dx%d) does not fit a %d px atlas page",
                         cp, w, h, page_size);
            }
            g->width = 0;
            g->height = 0;
            continue;
        }

        int page = fd->page_count - 1;
        int placed = 0;
        while (!placed) {
            if (page < 0) {
                if (fd->page_count >= max_pages || !page_new(fd, fd->page_count)) break;
                page = fd->page_count;
                fd->page_count++;
                shelf_x = shelf_y = shelf_h = 0;
            }
            if (shelf_x + cw > page_size) {
                shelf_x = 0;
                shelf_y += shelf_h;
                shelf_h = 0;
            }
            if (shelf_y + ch > page_size) {
                if (fd->page_count >= max_pages) {
                    if (!overflow_logged) {
                        overflow_logged = 1;
                        font_log(LOG_WARNING, "FONT: atlas full after %d page(s); glyphs dropped",
                                 fd->page_count);
                    }
                    break;
                }
                if (!page_new(fd, fd->page_count)) break;
                page = fd->page_count;
                fd->page_count++;
                shelf_x = shelf_y = shelf_h = 0;
                continue;
            }
            placed = 1;
        }
        if (!placed) {
            g->width = 0;
            g->height = 0;
            continue;
        }

        g->page = page;
        g->x = shelf_x + padding;
        g->y = shelf_y + padding;
        g->has_bitmap = 1;
        uint8_t *dst = fd->pages[page] + (size_t)g->y * (size_t)page_size + (size_t)g->x;
        stbtt_MakeCodepointBitmap(&info, dst, w, h, page_size, scale, scale, cp);
        g->bitmap = (uint8_t *)malloc((size_t)w * (size_t)h);
        if (g->bitmap) memcpy(g->bitmap, dst, (size_t)w * (size_t)h);
        shelf_x += cw;
        if (ch > shelf_h) shelf_h = ch;
    }

    if (fd->page_count == 0) {
        /* Every font needs a page-0 texture even if no glyph has a bitmap. */
        if (!page_new(fd, 0)) {
            v2d_font_free(fd);
            return NULL;
        }
        fd->page_count = 1;
    }

    return fd;
}

void v2d_font_free(V2dFontData *fd)
{
    if (!fd) return;
    v2d_font_free_pages(fd);
    if (fd->glyphs) {
        for (int i = 0; i < fd->glyph_count; i++) free(fd->glyphs[i].bitmap);
    }
    free(fd->pages);
    free(fd->page_handles);
    free(fd->glyphs);
    free(fd);
}

void v2d_font_free_pages(V2dFontData *fd)
{
    if (!fd || !fd->pages) return;
    for (int i = 0; i < fd->page_count; i++) {
        free(fd->pages[i]);
        fd->pages[i] = NULL;
    }
}

int v2d_font_find_glyph(const V2dFontData *fd, int codepoint)
{
    if (!fd || !fd->glyphs || fd->glyph_count <= 0) return -1;
    int fallback = 0;
    for (int i = 0; i < fd->glyph_count; i++) {
        if (fd->glyphs[i].value == 63) fallback = i;
        if (fd->glyphs[i].value == codepoint) return i;
    }
    if (fd->glyphs[0].value == codepoint) return 0;
    return fallback;
}

int v2d_font_decode_utf8(const char *text, int *bytes)
{
    const unsigned char *ptr = (const unsigned char *)text;
    int codepoint = 0x3f;
    *bytes = 1;

    if (0xf0 == (0xf8 & ptr[0])) {
        if (((ptr[1] & 0xC0) ^ 0x80) || ((ptr[2] & 0xC0) ^ 0x80) || ((ptr[3] & 0xC0) ^ 0x80)) {
            return codepoint;
        }
        codepoint = ((0x07 & ptr[0]) << 18) | ((0x3f & ptr[1]) << 12) |
                    ((0x3f & ptr[2]) << 6) | (0x3f & ptr[3]);
        *bytes = 4;
    } else if (0xe0 == (0xf0 & ptr[0])) {
        if (((ptr[1] & 0xC0) ^ 0x80) || ((ptr[2] & 0xC0) ^ 0x80)) return codepoint;
        codepoint = ((0x0f & ptr[0]) << 12) | ((0x3f & ptr[1]) << 6) | (0x3f & ptr[2]);
        *bytes = 3;
    } else if (0xc0 == (0xe0 & ptr[0])) {
        if ((ptr[1] & 0xC0) ^ 0x80) return codepoint;
        codepoint = ((0x1f & ptr[0]) << 6) | (0x3f & ptr[1]);
        *bytes = 2;
    } else if (0x00 == (0x80 & ptr[0])) {
        codepoint = ptr[0];
        *bytes = 1;
    }
    return codepoint;
}

int v2d_font_upload_pages(V2dFontData *fd, const V2dFontTexOps *ops)
{
    if (!fd || !fd->pages || !ops || !ops->create_page || !ops->destroy_page) return -1;
    for (int i = 0; i < fd->page_count; i++) {
        if (!fd->pages[i]) return -1;
        uint32_t h = ops->create_page(ops->ctx, fd->pages[i], fd->page_size, fd->page_size);
        if (!h) {
            for (int j = 0; j < i; j++) {
                if (fd->page_handles[j]) {
                    ops->destroy_page(ops->ctx, fd->page_handles[j]);
                    fd->page_handles[j] = 0;
                }
            }
            return -1;
        }
        fd->page_handles[i] = h;
    }
    return 0;
}

/* ---- registry ---- */

#define V2D_FONT_MAX_ENTRIES 16

typedef struct V2dFontEntry {
    int used;
    int alive;
    int is_default;
    V2dFontData *data;
    Font pub;
    Rectangle *recs;
    GlyphInfo *glyphs;
} V2dFontEntry;

static V2dFontEntry s_entries[V2D_FONT_MAX_ENTRIES];
static V2dFontTexOps s_ops;
static int s_ops_set;

void v2d__font_set_ops(const V2dFontTexOps *ops)
{
    if (ops) {
        s_ops = *ops;
        s_ops_set = ops->create_page && ops->destroy_page;
    } else {
        memset(&s_ops, 0, sizeof(s_ops));
        s_ops_set = 0;
    }
}

static V2dFontEntry *entry_by_handle(uint32_t handle)
{
    if (handle == 0u) return NULL;
    for (int i = 0; i < V2D_FONT_MAX_ENTRIES; i++) {
        V2dFontEntry *e = &s_entries[i];
        if (e->used && e->alive && e->pub.texture.id == handle) return e;
    }
    return NULL;
}

int v2d__font_register(V2dFontData *fd, int is_default, Font *out)
{
    if (!fd || fd->page_count <= 0 || fd->page_handles[0] == 0u) {
        font_log(LOG_WARNING, "FONT: cannot register font without a page-0 texture");
        return -1;
    }
    int slot = -1;
    for (int i = 0; i < V2D_FONT_MAX_ENTRIES; i++) {
        if (!s_entries[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        font_log(LOG_WARNING, "FONT: registry full (%d entries)", V2D_FONT_MAX_ENTRIES);
        return -1;
    }

    V2dFontEntry *e = &s_entries[slot];
    memset(e, 0, sizeof(*e));
    e->recs = (Rectangle *)calloc((size_t)fd->glyph_count, sizeof(Rectangle));
    e->glyphs = (GlyphInfo *)calloc((size_t)fd->glyph_count, sizeof(GlyphInfo));
    if (!e->recs || !e->glyphs) {
        free(e->recs);
        free(e->glyphs);
        memset(e, 0, sizeof(*e));
        return -1;
    }
    for (int i = 0; i < fd->glyph_count; i++) {
        const V2dGlyph *g = &fd->glyphs[i];
        e->glyphs[i].value = g->value;
        e->glyphs[i].offsetX = g->offset_x;
        e->glyphs[i].offsetY = g->offset_y;
        e->glyphs[i].advanceX = g->advance;
        if (g->has_bitmap && g->page == 0) {
            e->recs[i].x = (float)g->x;
            e->recs[i].y = (float)g->y;
            e->recs[i].width = (float)g->width;
            e->recs[i].height = (float)g->height;
        }
        if (g->bitmap && g->width > 0 && g->height > 0) {
            size_t n = (size_t)g->width * (size_t)g->height;
            uint8_t *ga = (uint8_t *)malloc(n * 2u);
            if (ga) {
                for (size_t p = 0; p < n; p++) {
                    ga[p * 2u] = 255u;
                    ga[p * 2u + 1u] = g->bitmap[p];
                }
                e->glyphs[i].image.data = ga;
                e->glyphs[i].image.width = g->width;
                e->glyphs[i].image.height = g->height;
                e->glyphs[i].image.mipmaps = 1;
                e->glyphs[i].image.format = PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA;
            }
        }
    }
    e->used = 1;
    e->alive = 1;
    e->is_default = is_default ? 1 : 0;
    e->data = fd;
    e->pub.baseSize = fd->base_size;
    e->pub.glyphCount = fd->glyph_count;
    e->pub.glyphPadding = fd->padding;
    e->pub.texture.id = fd->page_handles[0];
    e->pub.texture.width = fd->page_size;
    e->pub.texture.height = fd->page_size;
    e->pub.texture.mipmaps = 1;
    e->pub.texture.format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE;
    e->pub.recs = e->recs;
    e->pub.glyphs = e->glyphs;
    if (out) *out = e->pub;
    return slot;
}

const V2dFontData *v2d__font_data_for(const Font *font)
{
    if (!font) return NULL;
    V2dFontEntry *e = entry_by_handle(font->texture.id);
    return e ? e->data : NULL;
}

/* A8 glyph-page handles are drawable through DrawTexturePro as mask textures. */
int v2d__font_is_page_handle(uint32_t handle)
{
    if (handle == 0u) return 0;
    for (int i = 0; i < V2D_FONT_MAX_ENTRIES; i++) {
        V2dFontEntry *e = &s_entries[i];
        if (!e->used || !e->alive || !e->data || !e->data->page_handles) continue;
        for (int p = 0; p < e->data->page_count; p++) {
            if (e->data->page_handles[p] == handle) return 1;
        }
    }
    return 0;
}

static void free_entry_glyph_images(GlyphInfo *glyphs, int count)
{
    if (!glyphs) return;
    for (int i = 0; i < count; i++) free(glyphs[i].image.data);
}

int v2d__font_unload(const Font *font)
{
    if (!font || font->texture.id == 0u) return -1;
    V2dFontEntry *e = entry_by_handle(font->texture.id);
    if (!e) return -1;
    if (e->is_default) return -2;

    V2dFontData *fd = e->data;
    if (fd && s_ops_set) {
        for (int i = 0; i < fd->page_count; i++) {
            if (fd->page_handles[i]) {
                s_ops.destroy_page(s_ops.ctx, fd->page_handles[i]);
                fd->page_handles[i] = 0;
            }
        }
    }
    free_entry_glyph_images(e->glyphs, fd ? fd->glyph_count : e->pub.glyphCount);
    free(e->recs);
    free(e->glyphs);
    v2d_font_free(fd);
    memset(e, 0, sizeof(*e));
    return 0;
}

void v2d__font_shutdown_all(void)
{
    for (int i = 0; i < V2D_FONT_MAX_ENTRIES; i++) {
        V2dFontEntry *e = &s_entries[i];
        if (!e->used) continue;
        V2dFontData *fd = e->data;
        if (fd && s_ops_set) {
            for (int p = 0; p < fd->page_count; p++) {
                if (fd->page_handles[p]) {
                    s_ops.destroy_page(s_ops.ctx, fd->page_handles[p]);
                    fd->page_handles[p] = 0;
                }
            }
        }
        free_entry_glyph_images(e->glyphs, fd ? fd->glyph_count : e->pub.glyphCount);
        free(e->recs);
        free(e->glyphs);
        v2d_font_free(fd);
        memset(e, 0, sizeof(*e));
    }
}

void v2d__font_stats(uint32_t *fonts, uint32_t *glyphs, uint32_t *pages, uint32_t *bytes)
{
    uint32_t nf = 0, ng = 0, np = 0, nb = 0;
    for (int i = 0; i < V2D_FONT_MAX_ENTRIES; i++) {
        V2dFontEntry *e = &s_entries[i];
        if (!e->used || !e->alive || !e->data) continue;
        nf++;
        ng += (uint32_t)e->data->glyph_count;
        for (int p = 0; p < e->data->page_count; p++) {
            if (e->data->page_handles[p]) {
                np++;
                nb += (uint32_t)e->data->page_size * (uint32_t)e->data->page_size;
            }
        }
    }
    if (fonts) *fonts = nf;
    if (glyphs) *glyphs = ng;
    if (pages) *pages = np;
    if (bytes) *bytes = nb;
}

Font v2d__font_load_memory(const char *file_type, const uint8_t *data, int size, int font_size,
                           const int *codepoints, int count, int is_default, const char *tag)
{
    (void)file_type;
    if (!data || size <= 0 || font_size <= 0) {
        font_log(LOG_WARNING, "FONT: [%s] invalid font data", tag ? tag : "?");
        return font_default_or_empty();
    }
    if (!s_ops_set) {
        font_log(LOG_WARNING, "FONT: no texture provider for [%s] (InitWindow first)",
                 tag ? tag : "?");
        return font_default_or_empty();
    }
    V2dFontData *fd = v2d_font_build(data, size, font_size, codepoints, count,
                                     V2D_FONT_DEFAULT_PADDING, V2D_FONT_DEFAULT_PAGE_SIZE,
                                     V2D_FONT_DEFAULT_MAX_PAGES);
    if (!fd) {
        font_log(LOG_WARNING, "FONT: [%s] Failed to process TTF font data",
                 tag ? tag : "?");
        return font_default_or_empty();
    }
    if (v2d_font_upload_pages(fd, &s_ops) < 0) {
        font_log(LOG_WARNING, "FONT: [%s] Failed to upload atlas texture",
                 tag ? tag : "?");
        v2d_font_free(fd);
        return font_default_or_empty();
    }
    v2d_font_free_pages(fd);

    Font out;
    memset(&out, 0, sizeof(out));
    if (v2d__font_register(fd, is_default, &out) < 0) {
        for (int i = 0; i < fd->page_count; i++) {
            if (fd->page_handles[i]) s_ops.destroy_page(s_ops.ctx, fd->page_handles[i]);
        }
        v2d_font_free(fd);
        return font_default_or_empty();
    }
    font_log(LOG_INFO, "FONT: [%s] loaded successfully (%d pixel size | %d glyphs | %d page(s))",
             tag ? tag : "?", fd->base_size, fd->glyph_count, fd->page_count);
    return out;
}

int v2d__font_has_tex_ops(void)
{
    return s_ops_set;
}

int v2d__font_upload_default(V2dFontData *fd)
{
    if (!s_ops_set) return -1;
    return v2d_font_upload_pages(fd, &s_ops);
}

void v2d__font_destroy_default_page(uint32_t handle)
{
    if (handle && s_ops_set && s_ops.destroy_page) s_ops.destroy_page(s_ops.ctx, handle);
}

/* ---- public raylib API ---- */

static int has_font_ext(const char *file_name)
{
    const char *dot = file_name ? strrchr(file_name, '.') : NULL;
    if (!dot) return 0;
    char ext[8];
    size_t n = strlen(dot);
    if (n >= sizeof(ext)) return 0;
    for (size_t i = 0; i < n; i++) {
        char c = dot[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        ext[i] = c;
    }
    ext[n] = '\0';
    return strcmp(ext, ".ttf") == 0 || strcmp(ext, ".otf") == 0;
}

Font LoadFontFromMemory(const char *fileType, const unsigned char *fileData, int dataSize,
                        int fontSize, const int *codepoints, int codepointCount)
{
    if (!has_font_ext(fileType) || !fileType) {
        font_log(LOG_WARNING, "FONT: LoadFontFromMemory: unsupported font type '%s'",
                 fileType ? fileType : "?");
        return font_default_or_empty();
    }
    return v2d__font_load_memory(fileType, fileData, dataSize, fontSize, codepoints,
                                 codepointCount, 0, "memory");
}

Font LoadFontEx(const char *fileName, int fontSize, const int *codepoints, int codepointCount)
{
    if (!fileName) return font_default_or_empty();
    if (!LoadFileData || !UnloadFileData || !has_font_ext(fileName)) {
        font_log(LOG_WARNING, "FONT: [%s] Failed to load font (unsupported type or file I/O)",
                 fileName);
        return font_default_or_empty();
    }
    int size = 0;
    unsigned char *data = LoadFileData(fileName, &size);
    if (!data || size <= 0) {
        font_log(LOG_WARNING, "FONT: [%s] Failed to read font data", fileName);
        if (data) UnloadFileData(data);
        return font_default_or_empty();
    }
    Font font = v2d__font_load_memory(fileName, data, size, fontSize, codepoints,
                                      codepointCount, 0, fileName);
    UnloadFileData(data);
    return font;
}

Font LoadFont(const char *fileName)
{
    if (fileName && has_font_ext(fileName)) {
        return LoadFontEx(fileName, 32, NULL, 95);
    }
    font_log(LOG_WARNING, "FONT: [%s] unsupported font file (only .ttf/.otf)",
             fileName ? fileName : "?");
    return font_default_or_empty();
}

void UnloadFont(Font font)
{
    if (font.texture.id == 0u) return;
    int r = v2d__font_unload(&font);
    if (r == -2) {
        font_log(LOG_WARNING, "FONT: default font cannot be unloaded");
    } else if (r < 0) {
        font_log(LOG_WARNING, "FONT: UnloadFont: invalid handle 0x%08X",
                 (unsigned)font.texture.id);
    }
}

bool IsFontValid(Font font)
{
    return (font.baseSize > 0) && (font.glyphCount > 0) && (font.recs != NULL) &&
           (font.glyphs != NULL);
}
