#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "v2d_builtin_font.h"
#include "v2d_font.h"
#include "stb_truetype.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

/* Host stubs for symbols referenced by the portable core. */
Font GetFontDefault(void)
{
    Font f;
    memset(&f, 0, sizeof(f));
    return f;
}

static int s_pages_created;
static int s_pages_destroyed;

static uint32_t fake_create_page(void *ctx, const uint8_t *pixels, int w, int h)
{
    (void)ctx;
    if (!pixels || w <= 0 || h <= 0) return 0;
    s_pages_created++;
    return 0x5000u + (uint32_t)s_pages_created;
}

static void fake_destroy_page(void *ctx, uint32_t handle)
{
    (void)ctx;
    (void)handle;
    s_pages_destroyed++;
}

static int find_cp(const V2dFontData *fd, int cp)
{
    return v2d_font_find_glyph(fd, cp);
}

int main(void)
{
    const uint8_t *ttf = v2d_default_font_ttf;
    int ttf_size = (int)v2d_default_font_ttf_size;

    /* Default ASCII build at the raylib LoadFontEx default size. */
    V2dFontData *fd = v2d_font_build(ttf, ttf_size, 32, NULL, 0, 4, 1024, 8);
    CHECK(fd != NULL);
    if (!fd) return 1;
    CHECK(fd->base_size == 32);
    CHECK(fd->padding == 4);
    CHECK(fd->glyph_count == 95);
    CHECK(fd->page_count == 1);

    stbtt_fontinfo info;
    memset(&info, 0, sizeof(info));
    CHECK(stbtt_InitFont(&info, ttf, 0));
    float scale = stbtt_ScaleForPixelHeight(&info, 32.0f);
    int ascent = 0, descent = 0, line_gap = 0;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &line_gap);

    /* Metrics match a direct stb_truetype reference for known glyphs. */
    const int samples[] = { 'A', 'g', '?', 'W', 'M', 'j' };
    for (unsigned i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
        int cp = samples[i];
        int idx = find_cp(fd, cp);
        CHECK(idx >= 0);
        const V2dGlyph *g = &fd->glyphs[idx];
        CHECK(g->value == cp);
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetCodepointBitmapBox(&info, cp, scale, scale, &x0, &y0, &x1, &y1);
        int adv = 0;
        stbtt_GetCodepointHMetrics(&info, cp, &adv, NULL);
        CHECK(g->width == x1 - x0);
        CHECK(g->height == y1 - y0);
        CHECK(g->offset_x == x0);
        CHECK(g->offset_y == y0 + (int)((float)ascent * scale));
        CHECK(g->advance == (int)((float)adv * scale));
        CHECK(g->has_bitmap == 1);
        CHECK(g->page == 0);
        /* The rendered pixels equal stbtt_MakeCodepointBitmap. */
        uint8_t *ref = (uint8_t *)calloc((size_t)g->width * (size_t)g->height, 1);
        stbtt_MakeCodepointBitmap(&info, ref, g->width, g->height, g->width, scale, scale,
                                  cp);
        const uint8_t *got = fd->pages[0] + (size_t)g->y * 1024u + (size_t)g->x;
        int same = 1;
        for (int y = 0; y < g->height && same; y++) {
            if (memcmp(got + (size_t)y * 1024u, ref + (size_t)y * (size_t)g->width,
                       (size_t)g->width) != 0) {
                same = 0;
            }
        }
        CHECK(same);
        free(ref);
    }

    /* Space is a glyph with an advance only. */
    int sidx = find_cp(fd, ' ');
    CHECK(sidx >= 0);
    CHECK(fd->glyphs[sidx].value == ' ');
    CHECK(fd->glyphs[sidx].has_bitmap == 0);
    CHECK(fd->glyphs[sidx].advance > 0);

    /* Atlas layout: every inner glyph fits its page, padding ring is zero, no cells overlap. */
    for (int i = 0; i < fd->glyph_count; i++) {
        const V2dGlyph *g = &fd->glyphs[i];
        if (!g->has_bitmap) continue;
        CHECK(g->x >= fd->padding && g->y >= fd->padding);
        CHECK(g->x + g->width + fd->padding <= fd->page_size);
        CHECK(g->y + g->height + fd->padding <= fd->page_size);
        const uint8_t *page = fd->pages[g->page];
        for (int x = g->x - fd->padding; x < g->x + g->width + fd->padding; x++) {
            CHECK(page[(size_t)(g->y - fd->padding) * 1024u + (size_t)x] == 0);
            CHECK(page[(size_t)(g->y + g->height + fd->padding - 1) * 1024u + (size_t)x] == 0);
        }
        for (int y = g->y - fd->padding; y < g->y + g->height + fd->padding; y++) {
            CHECK(page[(size_t)y * 1024u + (size_t)(g->x - fd->padding)] == 0);
            CHECK(page[(size_t)y * 1024u + (size_t)(g->x + g->width + fd->padding - 1)] == 0);
        }
    }
    for (int i = 0; i < fd->glyph_count; i++) {
        const V2dGlyph *a = &fd->glyphs[i];
        if (!a->has_bitmap) continue;
        for (int j = i + 1; j < fd->glyph_count; j++) {
            const V2dGlyph *b = &fd->glyphs[j];
            if (!b->has_bitmap || b->page != a->page) continue;
            int ax0 = a->x - fd->padding, ay0 = a->y - fd->padding;
            int ax1 = a->x + a->width + fd->padding, ay1 = a->y + a->height + fd->padding;
            int bx0 = b->x - fd->padding, by0 = b->y - fd->padding;
            int bx1 = b->x + b->width + fd->padding, by1 = b->y + b->height + fd->padding;
            int overlap = !(ax1 <= bx0 || bx1 <= ax0 || ay1 <= by0 || by1 <= ay0);
            CHECK(!overlap);
        }
    }

    /* Fallback: missing codepoint resolves to '?'. */
    int qidx = find_cp(fd, '?');
    CHECK(qidx >= 0);
    CHECK(find_cp(fd, 0x2603) == qidx);

    /* 6.2 found-only semantics: codepoints absent from the font are not stored. */
    const int req[] = { 'A', 0x2603, 'B' };
    V2dFontData *only = v2d_font_build(ttf, ttf_size, 24, req, 3, 4, 1024, 8);
    CHECK(only != NULL);
    if (only) {
        CHECK(only->glyph_count == 2);
        CHECK(only->glyphs[0].value == 'A' && only->glyphs[1].value == 'B');
        CHECK(find_cp(only, 'A') == 0 && find_cp(only, 'B') == 1);
        CHECK(find_cp(only, 'Z') == 0); /* no '?' glyph: raylib falls back to index 0 */
        v2d_font_free(only);
    }

    /* UTF-8 decoding matches raylib GetCodepointNext. */
    int bytes = 0;
    CHECK(v2d_font_decode_utf8("A", &bytes) == 'A' && bytes == 1);
    CHECK(v2d_font_decode_utf8("\xC3\xA9", &bytes) == 0xE9 && bytes == 2);
    CHECK(v2d_font_decode_utf8("\xE2\x86\x92", &bytes) == 0x2192 && bytes == 3);
    CHECK(v2d_font_decode_utf8("\xF0\x9F\x98\x80", &bytes) == 0x1F600 && bytes == 4);
    CHECK(v2d_font_decode_utf8("\xFF", &bytes) == 0x3F && bytes == 1);
    CHECK(v2d_font_decode_utf8("\x80", &bytes) == 0x3F && bytes == 1);
    CHECK(v2d_font_decode_utf8("\xC3", &bytes) == 0x3F && bytes == 1);
    CHECK(v2d_font_decode_utf8("\xE2\x86", &bytes) == 0x3F && bytes == 1);

    /* Default font subset: all 197 codepoints fit one page at baseSize 10. */
    int cps[256];
    int n = 0;
    for (int c = 0x20; c <= 0x7E; c++) cps[n++] = c;
    for (int c = 0xA0; c <= 0xFF; c++) cps[n++] = c;
    cps[n++] = 0x2588;
    cps[n++] = 0x2192;
    cps[n++] = 0x2665;
    cps[n++] = 0x2022;
    cps[n++] = 0x2605;
    cps[n++] = 0x2713;
    V2dFontData *def = v2d_font_build(ttf, ttf_size, 10, cps, n, 4, 1024, 8);
    CHECK(def != NULL);
    if (def) {
        CHECK(def->glyph_count == n);
        CHECK(def->page_count == 1);
        CHECK(find_cp(def, 0x2588) >= 0);
        CHECK(def->glyphs[find_cp(def, 0x2588)].has_bitmap);
        v2d_font_free(def);
    }

    /* Multi-page atlas: small pages force a second page; glyphs stay separated by page. */
    int page_letters = 0;
    for (int c = 'A'; c <= 'Z'; c++) cps[page_letters++] = c;
    V2dFontData *multi = v2d_font_build(ttf, ttf_size, 64, cps, page_letters, 4, 128, 8);
    CHECK(multi != NULL);
    if (multi) {
        CHECK(multi->glyph_count == page_letters);
        CHECK(multi->page_count >= 2);
        for (int i = 0; i < multi->glyph_count; i++) {
            const V2dGlyph *g = &multi->glyphs[i];
            if (!g->has_bitmap) continue;
            CHECK(g->page >= 0 && g->page < multi->page_count);
            CHECK(g->x + g->width + multi->padding <= multi->page_size);
            CHECK(g->y + g->height + multi->padding <= multi->page_size);
        }
        v2d_font_free(multi);
    }

    /* Page cap overflow: glyphs that do not fit are dropped, build still succeeds. */
    V2dFontData *capped = v2d_font_build(ttf, ttf_size, 64, cps, page_letters, 4, 128, 1);
    CHECK(capped != NULL);
    if (capped) {
        CHECK(capped->page_count == 1);
        int dropped = 0;
        for (int i = 0; i < capped->glyph_count; i++) {
            if (!capped->glyphs[i].has_bitmap) dropped++;
        }
        CHECK(dropped > 0);
        v2d_font_free(capped);
    }

    /* Upload provider: each page gets one handle; destroy callback frees it. */
    V2dFontData *up = v2d_font_build(ttf, ttf_size, 24, req, 3, 4, 1024, 8);
    CHECK(up != NULL);
    if (up) {
        V2dFontTexOps ops = { NULL, fake_create_page, fake_destroy_page };
        s_pages_created = 0;
        s_pages_destroyed = 0;
        CHECK(v2d_font_upload_pages(up, &ops) == 0);
        CHECK(s_pages_created == up->page_count);
        CHECK(up->page_handles[0] == 0x5001u);
        ops.destroy_page(ops.ctx, up->page_handles[0]);
        CHECK(s_pages_destroyed == 1);
        v2d_font_free(up);
    }

    v2d_font_free(fd);

    if (s_failures) {
        fprintf(stderr, "test_font: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_font: ok\n");
    return 0;
}
