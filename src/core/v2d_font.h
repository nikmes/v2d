#ifndef V2D_FONT_H
#define V2D_FONT_H

#include <stdint.h>

#include "raylib.h"

#define V2D_FONT_DEFAULT_PADDING 4
#define V2D_FONT_DEFAULT_PAGE_SIZE 1024
#define V2D_FONT_DEFAULT_MAX_PAGES 8

typedef struct V2dGlyph {
    int value;
    int advance;
    int offset_x;
    int offset_y;
    int width;
    int height;
    int page; /* atlas page index, -1 when the glyph has no bitmap */
    int x;    /* inner glyph rect in the page */
    int y;
    int has_bitmap;
    uint8_t *bitmap; /* retained A8 coverage copy (glyph width x height) */
} V2dGlyph;

typedef struct V2dFontData {
    int base_size;
    int padding;
    int page_size;
    int page_count;
    int glyph_count;
    V2dGlyph *glyphs;
    uint8_t **pages;        /* CPU A8 pages during build; NULL once freed */
    uint32_t *page_handles; /* GPU texture handles, filled by upload */
} V2dFontData;

typedef struct V2dFontTexOps {
    void *ctx;
    uint32_t (*create_page)(void *ctx, const uint8_t *pixels, int w, int h);
    void (*destroy_page)(void *ctx, uint32_t handle);
} V2dFontTexOps;

/* Portable font build: parse TTF, rasterize the requested codepoints at base_size,
 * pack them into linear A8 pages. Returns NULL on parse failure / no glyphs. */
V2dFontData *v2d_font_build(const uint8_t *ttf, int ttf_size, int base_size,
                            const int *codepoints, int codepoint_count, int padding,
                            int page_size, int max_pages);
void v2d_font_free(V2dFontData *fd);
int v2d_font_find_glyph(const V2dFontData *fd, int codepoint);
int v2d_font_decode_utf8(const char *text, int *bytes);
int v2d_font_upload_pages(V2dFontData *fd, const V2dFontTexOps *ops);
void v2d_font_free_pages(V2dFontData *fd);

/* Provider + registry */
void v2d__font_set_ops(const V2dFontTexOps *ops);
int v2d__font_register(V2dFontData *fd, int is_default, Font *out);
int v2d__font_has_tex_ops(void);
int v2d__font_upload_default(V2dFontData *fd);
void v2d__font_destroy_default_page(uint32_t handle);
Font v2d__font_load_memory(const char *file_type, const uint8_t *data, int size, int font_size,
                           const int *codepoints, int count, int is_default, const char *tag);
const V2dFontData *v2d__font_data_for(const Font *font);
int v2d__font_is_page_handle(uint32_t handle);
int v2d__font_unload(const Font *font);
void v2d__font_shutdown_all(void);
void v2d__font_stats(uint32_t *fonts, uint32_t *glyphs, uint32_t *pages, uint32_t *bytes);

#endif /* V2D_FONT_H */
