#include "v2d_text.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "v2d_batch.h"
#include "v2d_draw.h"

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));

static int s_line_spacing = 2;
static int s_invalid_font_logged;

static void text_log(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

int v2d__text_line_spacing(void)
{
    return s_line_spacing;
}

static uint32_t pack_color(Color c)
{
    return ((uint32_t)c.r << 24) | ((uint32_t)c.g << 16) | ((uint32_t)c.b << 8) | (uint32_t)c.a;
}

/* Resolve the internal font data for a public Font, falling back to the default font when
 * the handle is zero or stale (raylib falls back for texture.id == 0). */
static const V2dFontData *resolve_font(const Font *font)
{
    if (!font) return NULL;
    const V2dFontData *fd = v2d__font_data_for(font);
    if (fd) return fd;
    if (font->texture.id != 0u && !s_invalid_font_logged) {
        s_invalid_font_logged = 1;
        text_log(LOG_WARNING, "TEXT: font handle 0x%08X is invalid/stale, using default font",
                 (unsigned)font->texture.id);
    }
    Font def = GetFontDefault();
    if (def.texture.id != 0u) return v2d__font_data_for(&def);
    return NULL;
}

int v2d_text_draw_glyph_data(const V2dFontData *fd, int glyph_index, float x, float y,
                             float font_size, Color tint, uint8_t blend)
{
    if (!fd || glyph_index < 0 || glyph_index >= fd->glyph_count) return -1;
    V2dBatch *b = v2d__draw_batch();
    if (!b) return -1;
    const V2dGlyph *g = &fd->glyphs[glyph_index];
    if (!g->has_bitmap || g->page < 0 || g->page >= fd->page_count) return 0;
    uint32_t tex = fd->page_handles[g->page];
    if (tex == 0u) return 0;

    float scale = font_size / (float)fd->base_size;
    float pad = (float)fd->padding;
    float dst_x = x + (float)g->offset_x * scale - pad * scale;
    float dst_y = y + (float)g->offset_y * scale - pad * scale;
    float dst_w = ((float)g->width + 2.0f * pad) * scale;
    float dst_h = ((float)g->height + 2.0f * pad) * scale;
    float src_x = (float)(g->x - fd->padding);
    float src_y = (float)(g->y - fd->padding);
    float src_w = (float)g->width + 2.0f * pad;
    float src_h = (float)g->height + 2.0f * pad;
    float inv = 1.0f / (float)fd->page_size;
    float u0 = src_x * inv;
    float v0 = src_y * inv;
    float u1 = (src_x + src_w) * inv;
    float v1 = (src_y + src_h) * inv;

    if (!v2d__draw_custom_begin(b, tex)) {
        v2d_batch_set_state(b, V2D_PROG_MASK, blend);
        v2d_batch_set_texture(b, tex);
    }
    uint32_t rgba = pack_color(tint);
    return v2d_batch_add_quad_fast(b, dst_x, dst_y, dst_x + dst_w, dst_y,
                                   dst_x, dst_y + dst_h, dst_x + dst_w, dst_y + dst_h,
                                   u0, v0, u1, v1, rgba);
}

int v2d_text_draw_data(const V2dFontData *fd, const char *text, float x, float y,
                       float font_size, float spacing, Color tint, uint8_t blend)
{
    if (!fd || !text || font_size <= 0.0f) return -1;
    int size = (int)strlen(text);
    float scale = font_size / (float)fd->base_size;
    float offset_y = 0.0f;
    float offset_x = 0.0f;

    for (int i = 0; i < size;) {
        int bytes = 0;
        int cp = v2d_font_decode_utf8(text + i, &bytes);
        int idx = v2d_font_find_glyph(fd, cp);
        if (cp == '\n') {
            offset_y += font_size + (float)s_line_spacing;
            offset_x = 0.0f;
        } else {
            if (cp != ' ' && cp != '\t' && idx >= 0) {
                v2d_text_draw_glyph_data(fd, idx, x + offset_x, y + offset_y, font_size, tint,
                                         blend);
            }
            if (idx >= 0) {
                const V2dGlyph *g = &fd->glyphs[idx];
                if (g->advance == 0) {
                    offset_x += (float)g->width * scale + spacing;
                } else {
                    offset_x += (float)g->advance * scale + spacing;
                }
            }
        }
        i += bytes;
    }
    return 0;
}

Vector2 v2d_text_measure_data(const V2dFontData *fd, const char *text, float font_size,
                              float spacing)
{
    Vector2 out = { 0.0f, 0.0f };
    if (!fd || !text || text[0] == '\0') return out;

    int size = (int)strlen(text);
    int temp_byte_counter = 0;
    int byte_counter = 0;
    float text_width = 0.0f;
    float temp_text_width = 0.0f;
    float text_height = font_size;
    float scale = font_size / (float)fd->base_size;

    for (int i = 0; i < size;) {
        byte_counter++;
        int bytes = 0;
        int letter = v2d_font_decode_utf8(text + i, &bytes);
        int idx = v2d_font_find_glyph(fd, letter);
        i += bytes;

        if (letter != '\n') {
            if (idx >= 0) {
                const V2dGlyph *g = &fd->glyphs[idx];
                if (g->advance > 0) text_width += (float)g->advance;
                else text_width += (float)(g->width + g->offset_x);
            }
        } else {
            if (temp_text_width < text_width) temp_text_width = text_width;
            byte_counter = 0;
            text_width = 0.0f;
            text_height += font_size + (float)s_line_spacing;
        }
        if (temp_byte_counter < byte_counter) temp_byte_counter = byte_counter;
    }
    if (temp_text_width < text_width) temp_text_width = text_width;

    out.x = temp_text_width * scale + (float)((temp_byte_counter - 1) * spacing);
    out.y = text_height;
    return out;
}

/* ---- public raylib text API ---- */

void DrawTextEx(Font font, const char *text, Vector2 position, float fontSize, float spacing,
                Color tint)
{
    if (font.texture.id == 0u) font = GetFontDefault();
    const V2dFontData *fd = resolve_font(&font);
    if (!fd) return;
    v2d_text_draw_data(fd, text, position.x, position.y, fontSize, spacing, tint,
                       v2d__draw_blend());
}

void DrawTextCodepoint(Font font, int codepoint, Vector2 position, float fontSize, Color tint)
{
    if (font.texture.id == 0u) font = GetFontDefault();
    const V2dFontData *fd = resolve_font(&font);
    if (!fd) return;
    int idx = v2d_font_find_glyph(fd, codepoint);
    if (idx < 0) return;
    v2d_text_draw_glyph_data(fd, idx, position.x, position.y, fontSize, tint,
                             v2d__draw_blend());
}

void DrawText(const char *text, int posX, int posY, int fontSize, Color color)
{
    Font def = GetFontDefault();
    if (def.texture.id == 0u) return;
    int default_font_size = 10;
    if (fontSize < default_font_size) fontSize = default_font_size;
    int spacing = fontSize / default_font_size;
    DrawTextEx(def, text, (Vector2){ (float)posX, (float)posY }, (float)fontSize,
               (float)spacing, color);
}

Vector2 MeasureTextEx(Font font, const char *text, float fontSize, float spacing)
{
    Vector2 size = { 0.0f, 0.0f };
    if (font.texture.id == 0u || !text || text[0] == '\0') return size;
    const V2dFontData *fd = resolve_font(&font);
    if (!fd) return size;
    return v2d_text_measure_data(fd, text, fontSize, spacing);
}

int MeasureText(const char *text, int fontSize)
{
    Vector2 size = { 0.0f, 0.0f };
    Font def = GetFontDefault();
    if (def.texture.id != 0u) {
        int default_font_size = 10;
        if (fontSize < default_font_size) fontSize = default_font_size;
        int spacing = fontSize / default_font_size;
        size = MeasureTextEx(def, text, (float)fontSize, (float)spacing);
    }
    return (int)size.x;
}

void SetTextLineSpacing(int spacing)
{
    s_line_spacing = spacing;
}

const char *TextFormat(const char *text, ...)
{
    static char buffer[1024];
    if (!text) {
        buffer[0] = '\0';
        return buffer;
    }
    va_list args;
    va_start(args, text);
    vsnprintf(buffer, sizeof(buffer), text, args);
    va_end(args);
    buffer[sizeof(buffer) - 1] = '\0';
    return buffer;
}

void DrawFPS(int posX, int posY)
{
    Color color = LIME;
    int fps = GetFPS();
    if ((fps < 30) && (fps >= 15)) color = ORANGE;
    else if (fps < 15) color = RED;
    DrawText(TextFormat("%2i FPS", fps), posX, posY, 20, color);
}

/* ---- S10 text extras: DrawTextPro, DrawTextCodepoints, MeasureTextCodepoints ---- */

static int text_draw_glyph_rotated(const V2dFontData *fd, int glyph_index, float x, float y,
                                   float font_size, Color tint, uint8_t blend, Vector2 position,
                                   Vector2 origin, float rotation)
{
    if (!fd || glyph_index < 0 || glyph_index >= fd->glyph_count) return -1;
    V2dBatch *b = v2d__draw_batch();
    if (!b) return -1;
    const V2dGlyph *g = &fd->glyphs[glyph_index];
    if (!g->has_bitmap || g->page < 0 || g->page >= fd->page_count) return 0;
    uint32_t tex = fd->page_handles[g->page];
    if (tex == 0u) return 0;

    float scale = font_size / (float)fd->base_size;
    float pad = (float)fd->padding;
    float lx = x + (float)g->offset_x * scale - pad * scale;
    float ly = y + (float)g->offset_y * scale - pad * scale;
    float lw = ((float)g->width + 2.0f * pad) * scale;
    float lh = ((float)g->height + 2.0f * pad) * scale;
    float src_x = (float)(g->x - fd->padding);
    float src_y = (float)(g->y - fd->padding);
    float src_w = (float)g->width + 2.0f * pad;
    float src_h = (float)g->height + 2.0f * pad;
    float inv = 1.0f / (float)fd->page_size;
    float u0 = src_x * inv;
    float v0 = src_y * inv;
    float u1 = (src_x + src_w) * inv;
    float v1 = (src_y + src_h) * inv;

    float c = cosf(rotation * DEG2RAD);
    float s = sinf(rotation * DEG2RAD);
    Vector2 local[4] = { { lx, ly }, { lx + lw, ly }, { lx, ly + lh }, { lx + lw, ly + lh } };
    V2dBatchVert v[4];
    float uu[4] = { u0, u1, u0, u1 };
    float vv[4] = { v0, v0, v1, v1 };
    for (int i = 0; i < 4; i++) {
        float qx = local[i].x - origin.x;
        float qy = local[i].y - origin.y;
        v[i].x = position.x + qx * c - qy * s;
        v[i].y = position.y + qx * s + qy * c;
        v[i].u = uu[i];
        v[i].v = vv[i];
        v[i].rgba = pack_color(tint);
    }
    if (!v2d__draw_custom_begin(b, tex)) {
        v2d_batch_set_state(b, V2D_PROG_MASK, blend);
        v2d_batch_set_texture(b, tex);
    }
    return v2d_batch_add_quad_verts(b, v);
}

void DrawTextPro(Font font, const char *text, Vector2 position, Vector2 origin, float rotation,
                 float fontSize, float spacing, Color tint)
{
    if (!text || fontSize <= 0.0f) return;
    if (font.texture.id == 0u) font = GetFontDefault();
    const V2dFontData *fd = resolve_font(&font);
    if (!fd) return;
    int size = (int)strlen(text);
    float scale = fontSize / (float)fd->base_size;
    float offset_y = 0.0f;
    float offset_x = 0.0f;
    uint8_t blend = v2d__draw_blend();
    for (int i = 0; i < size;) {
        int bytes = 0;
        int cp = v2d_font_decode_utf8(text + i, &bytes);
        int idx = v2d_font_find_glyph(fd, cp);
        if (cp == '\n') {
            offset_y += fontSize + (float)s_line_spacing;
            offset_x = 0.0f;
        } else {
            if (cp != ' ' && cp != '\t' && idx >= 0) {
                text_draw_glyph_rotated(fd, idx, offset_x, offset_y, fontSize, tint, blend,
                                        position, origin, rotation);
            }
            if (idx >= 0) {
                const V2dGlyph *g = &fd->glyphs[idx];
                if (g->advance == 0) offset_x += (float)g->width * scale + spacing;
                else offset_x += (float)g->advance * scale + spacing;
            }
        }
        i += bytes;
    }
}

void DrawTextCodepoints(Font font, const int *codepoints, int codepointCount, Vector2 position,
                        float fontSize, float spacing, Color tint)
{
    if (!codepoints || codepointCount <= 0 || fontSize <= 0.0f) return;
    if (font.texture.id == 0u) font = GetFontDefault();
    const V2dFontData *fd = resolve_font(&font);
    if (!fd) return;
    float scale = fontSize / (float)fd->base_size;
    float offset_y = 0.0f;
    float offset_x = 0.0f;
    uint8_t blend = v2d__draw_blend();
    for (int i = 0; i < codepointCount; i++) {
        int cp = codepoints[i];
        int idx = v2d_font_find_glyph(fd, cp);
        if (cp == '\n') {
            offset_y += fontSize + (float)s_line_spacing;
            offset_x = 0.0f;
        } else {
            if (cp != ' ' && cp != '\t' && idx >= 0) {
                v2d_text_draw_glyph_data(fd, idx, position.x + offset_x, position.y + offset_y,
                                         fontSize, tint, blend);
            }
            if (idx >= 0) {
                const V2dGlyph *g = &fd->glyphs[idx];
                if (g->advance == 0) offset_x += (float)g->width * scale + spacing;
                else offset_x += (float)g->advance * scale + spacing;
            }
        }
    }
}

Vector2 MeasureTextCodepoints(Font font, const int *codepoints, int length, float fontSize,
                              float spacing)
{
    Vector2 out = { 0.0f, 0.0f };
    if (!codepoints || length <= 0 || fontSize <= 0.0f) return out;
    if (font.texture.id == 0u) font = GetFontDefault();
    const V2dFontData *fd = resolve_font(&font);
    if (!fd) return out;
    float scale = fontSize / (float)fd->base_size;
    float text_width = 0.0f;
    float temp_width = 0.0f;
    float text_height = fontSize;
    int max_chars = 0;
    int cur_chars = 0;
    for (int i = 0; i < length; i++) {
        int cp = codepoints[i];
        int idx = v2d_font_find_glyph(fd, cp);
        if (cp == '\n') {
            if (temp_width < text_width) temp_width = text_width;
            text_width = 0.0f;
            text_height += fontSize + (float)s_line_spacing;
            cur_chars = 0;
        } else {
            cur_chars++;
            if (idx >= 0) {
                const V2dGlyph *g = &fd->glyphs[idx];
                if (g->advance > 0) text_width += (float)g->advance;
                else text_width += (float)(g->width + g->offset_x);
            }
            if (cur_chars > max_chars) max_chars = cur_chars;
        }
    }
    if (temp_width < text_width) temp_width = text_width;
    out.x = temp_width * scale + (float)((max_chars > 0 ? max_chars - 1 : 0) * spacing);
    out.y = text_height;
    return out;
}
