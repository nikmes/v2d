#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "v2d_batch.h"
#include "v2d_builtin_font.h"
#include "v2d_draw.h"
#include "v2d_font.h"
#include "v2d_text.h"
#include "v2d_vertex.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static Font s_default;
static int s_fps = 60;
static int s_pages_created;
static int s_pages_destroyed;

Font GetFontDefault(void)
{
    return s_default;
}

int GetFPS(void)
{
    return s_fps;
}

static uint32_t fake_create_page(void *ctx, const uint8_t *pixels, int w, int h)
{
    (void)ctx;
    if (!pixels || w <= 0 || h <= 0) return 0;
    s_pages_created++;
    return 0x7000u + (uint32_t)s_pages_created;
}

static void fake_destroy_page(void *ctx, uint32_t handle)
{
    (void)ctx;
    (void)handle;
    s_pages_destroyed++;
}

/* LoadFontEx/LoadFont file I/O stub backed by the embedded default font. */
static int s_fail_read;
unsigned char *LoadFileData(const char *fileName, int *dataSize)
{
    if (!fileName || s_fail_read) {
        if (dataSize) *dataSize = 0;
        return NULL;
    }
    if (strcmp(fileName, "missing.ttf") == 0) {
        if (dataSize) *dataSize = 0;
        return NULL;
    }
    unsigned char *copy = (unsigned char *)malloc(v2d_default_font_ttf_size);
    if (!copy) return NULL;
    memcpy(copy, v2d_default_font_ttf, v2d_default_font_ttf_size);
    if (dataSize) *dataSize = (int)v2d_default_font_ttf_size;
    return copy;
}

void UnloadFileData(unsigned char *data)
{
    free(data);
}

static uint8_t s_vmem[64 * 1024];
static uint8_t s_cmem[4096];
static V2dBatch s_batch;

static void reset_batch(void)
{
    memset(s_vmem, 0, sizeof(s_vmem));
    memset(s_cmem, 0, sizeof(s_cmem));
    v2d_batch_init(&s_batch, s_vmem, sizeof(s_vmem), s_cmem, sizeof(s_cmem), 960, 544);
    v2d__draw_set_batch(&s_batch);
    v2d__draw_set_blend(V2D_BLEND_ALPHA);
}

static void flush_quads(void)
{
    v2d_batch_flush(&s_batch);
}

static const V2dVertex *verts(void)
{
    return (const V2dVertex *)s_vmem;
}

static uint32_t quad_total(void)
{
    uint32_t n = 0;
    const V2dDrawCmd *c = v2d_batch_commands(&s_batch);
    uint32_t count = v2d_batch_command_count(&s_batch);
    for (uint32_t i = 0; i < count; i++) {
        if (c[i].kind == V2D_CMD_RUN) n += c[i].quad_count;
    }
    return n;
}

static int near_px(float got16, float want)
{
    float got = (float)got16 / 16.0f;
    return fabsf(got - want) <= 0.07f;
}

int main(void)
{
    V2dFontTexOps ops = { NULL, fake_create_page, fake_destroy_page };
    v2d__font_set_ops(&ops);

    Font def = v2d__font_load_memory(".ttf", v2d_default_font_ttf,
                                     (int)v2d_default_font_ttf_size, 32, NULL, 0, 1,
                                     "test-default");
    s_default = def;
    CHECK(IsFontValid(def));
    CHECK(def.baseSize == 32);
    CHECK(def.glyphCount == 95);
    CHECK(def.glyphPadding == 4);
    CHECK(def.texture.id == 0x7001u);
    CHECK(def.texture.width == 1024 && def.texture.height == 1024);
    CHECK(def.texture.mipmaps == 1);
    CHECK(def.texture.format == PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
    CHECK(def.recs != NULL && def.glyphs != NULL);
    CHECK(def.glyphs[0].value == 32);
    CHECK(def.glyphs[0].image.data == NULL);

    const V2dFontData *fd = v2d__font_data_for(&def);
    CHECK(fd != NULL);
    if (!fd) return 1;

    /* DrawTextEx: order, positions, source rect/UVs, padding expansion, tint. */
    reset_batch();
    DrawTextEx(def, "Hi", (Vector2){ 10.0f, 20.0f }, 32.0f, 4.0f, WHITE);
    flush_quads();
    CHECK(v2d_batch_error(&s_batch) == 0);
    CHECK(v2d_batch_command_count(&s_batch) == 1u);
    const V2dDrawCmd *cmd = v2d_batch_commands(&s_batch);
    CHECK(cmd[0].kind == V2D_CMD_RUN);
    CHECK(cmd[0].program == V2D_PROG_MASK);
    CHECK(cmd[0].blend == V2D_BLEND_ALPHA);
    CHECK(cmd[0].u.run.texture == def.texture.id);
    CHECK(cmd[0].quad_count == 2u);
    const V2dVertex *v = verts();
    const V2dGlyph *gH = &fd->glyphs[v2d_font_find_glyph(fd, 'H')];
    const V2dGlyph *gi = &fd->glyphs[v2d_font_find_glyph(fd, 'i')];
    float pad = (float)fd->padding;
    CHECK(near_px((float)v[0].x, 10.0f + (float)gH->offset_x - pad));
    CHECK(near_px((float)v[0].y, 20.0f + (float)gH->offset_y - pad));
    CHECK(near_px((float)v[1].x, 10.0f + (float)gH->offset_x - pad + (float)gH->width + 2 * pad));
    CHECK(near_px((float)v[3].y, 20.0f + (float)gH->offset_y - pad + (float)gH->height + 2 * pad));
    float u0 = (float)(gH->x - fd->padding) / 1024.0f;
    float v0 = (float)(gH->y - fd->padding) / 1024.0f;
    CHECK(v[0].u == v2d_f16_from_float(u0));
    CHECK(v[0].v == v2d_f16_from_float(v0));
    CHECK(v[1].u == v2d_f16_from_float((float)(gH->x - fd->padding + gH->width + 2 * fd->padding) / 1024.0f));
    float advH = (float)gH->advance;
    CHECK(near_px((float)v[4].x, 10.0f + advH + 4.0f + (float)gi->offset_x - pad));
    CHECK(v[0].a == 255 && v[0].r == 255 && v[0].g == 255 && v[0].b == 255);

    /* Tint is premultiplied at vertex conversion. */
    reset_batch();
    DrawTextEx(def, "A", (Vector2){ 0.0f, 0.0f }, 32.0f, 0.0f, (Color){ 200, 100, 50, 128 });
    flush_quads();
    CHECK(verts()[0].r == 100 && verts()[0].g == 50 && verts()[0].b == 25 && verts()[0].a == 128);

    /* Scaling: fontSize/baseSize scales offsets and advances. */
    reset_batch();
    DrawTextEx(def, "Hi", (Vector2){ 0.0f, 0.0f }, 64.0f, 8.0f, WHITE);
    flush_quads();
    v = verts();
    CHECK(near_px((float)v[0].x, ((float)gH->offset_x - pad) * 2.0f));
    CHECK(near_px((float)v[1].x, ((float)gH->offset_x - pad + (float)gH->width + 2 * pad) * 2.0f));
    CHECK(near_px((float)v[4].x, advH * 2.0f + 8.0f + ((float)gi->offset_x - pad) * 2.0f));

    /* Line breaks and SetTextLineSpacing affect drawing and measuring. */
    SetTextLineSpacing(2);
    reset_batch();
    DrawTextEx(def, "A\nB", (Vector2){ 0.0f, 0.0f }, 32.0f, 0.0f, WHITE);
    flush_quads();
    CHECK(quad_total() == 2u);
    v = verts();
    const V2dGlyph *gA = &fd->glyphs[v2d_font_find_glyph(fd, 'A')];
    const V2dGlyph *gB = &fd->glyphs[v2d_font_find_glyph(fd, 'B')];
    CHECK(near_px((float)v[4].x, (float)gB->offset_x - pad));
    CHECK(near_px((float)v[4].y, 32.0f + 2.0f + (float)gB->offset_y - pad));
    (void)gA;

    SetTextLineSpacing(10);
    reset_batch();
    DrawTextEx(def, "A\nB", (Vector2){ 0.0f, 0.0f }, 32.0f, 0.0f, WHITE);
    flush_quads();
    v = verts();
    CHECK(near_px((float)v[4].y, 32.0f + 10.0f + (float)gB->offset_y - pad));
    Vector2 m2 = MeasureTextEx(def, "A\nB", 32.0f, 0.0f);
    CHECK(m2.y == 32.0f + 32.0f + 10.0f);
    SetTextLineSpacing(2);

    /* MeasureTextEx matches the raylib 6.2 formula and drawn advances. */
    const V2dGlyph *g0 = &fd->glyphs[v2d_font_find_glyph(fd, 'A')];
    const V2dGlyph *g1 = &fd->glyphs[v2d_font_find_glyph(fd, 'B')];
    Vector2 mAB = MeasureTextEx(def, "AB", 32.0f, 4.0f);
    CHECK(fabsf(mAB.x - ((float)(g0->advance + g1->advance) + 4.0f)) < 0.01f);
    CHECK(mAB.y == 32.0f);
    Vector2 mABs = MeasureTextEx(def, "AB", 64.0f, 8.0f);
    CHECK(fabsf(mABs.x - ((float)(g0->advance + g1->advance) * 2.0f + 8.0f)) < 0.01f);
    Vector2 mABL = MeasureTextEx(def, "AB\nC", 32.0f, 4.0f);
    CHECK(fabsf(mABL.x - ((float)(g0->advance + g1->advance) + 4.0f)) < 0.01f);
    CHECK(mABL.y == 32.0f + 32.0f + 2.0f);
    Vector2 mEmpty = MeasureTextEx(def, "", 32.0f, 4.0f);
    CHECK(mEmpty.x == 0.0f && mEmpty.y == 0.0f);
    Vector2 mOne = MeasureTextEx(def, "A", 32.0f, 4.0f);
    CHECK(fabsf((mAB.x - mOne.x) - ((float)g1->advance + 4.0f)) < 0.01f);

    /* Draw advance between glyph quads equals the measured difference. */
    reset_batch();
    DrawTextEx(def, "AB", (Vector2){ 0.0f, 0.0f }, 32.0f, 4.0f, WHITE);
    flush_quads();
    v = verts();
    float dx = (float)(v[4].x - v[0].x) / 16.0f;
    float want_dx = (float)g0->advance + 4.0f + (float)(g1->offset_x - g0->offset_x);
    CHECK(fabsf(dx - want_dx) <= 0.07f);
    CHECK(fabsf((mAB.x - mOne.x) - ((float)g1->advance + 4.0f)) < 0.01f);

    /* UTF-8 multibyte codepoints and invalid-byte fallback. */
    reset_batch();
    DrawTextEx(def, "\xC3\xA9\xE2\x86\x92", (Vector2){ 0.0f, 0.0f }, 32.0f, 0.0f, WHITE);
    flush_quads();
    CHECK(quad_total() == 2u);
    reset_batch();
    DrawTextEx(def, "\xFF!", (Vector2){ 0.0f, 0.0f }, 32.0f, 0.0f, WHITE);
    flush_quads();
    CHECK(quad_total() == 2u);
    Vector2 mUtf = MeasureTextEx(def, "\xC3\xA9", 32.0f, 4.0f);
    const V2dGlyph *gE = &fd->glyphs[v2d_font_find_glyph(fd, 0xE9)];
    CHECK(fabsf(mUtf.x - (float)gE->advance) < 0.01f); /* one codepoint, no spacing */

    /* DrawText uses the default font, clamps size to 10 and spacing=size/10. */
    SetTextLineSpacing(2);
    reset_batch();
    DrawText("A", 0, 0, 5, WHITE);
    flush_quads();
    CHECK(quad_total() == 1u);
    v = verts();
    const V2dGlyph *gA0 = &fd->glyphs[v2d_font_find_glyph(fd, 'A')];
    float scale10 = 10.0f / 32.0f;
    CHECK(near_px((float)v[0].x, ((float)gA0->offset_x - pad) * scale10));
    CHECK(fabsf(((float)v[1].x - (float)v[0].x) / 16.0f -
                ((float)gA0->width + 2 * pad) * scale10) <= 0.07f);
    reset_batch();
    DrawText("AB", 0, 0, 20, WHITE);
    flush_quads();
    CHECK(quad_total() == 2u);
    v = verts();
    float scale20 = 20.0f / 32.0f;
    CHECK(near_px((float)v[4].x, (float)gA0->advance * scale20 + 2.0f + ((float)g1->offset_x - pad) * scale20));
    CHECK(MeasureText("AB", 20) == (int)MeasureTextEx(def, "AB", 20.0f, 2.0f).x);

    /* DrawFPS: "%2i FPS" at size 20, LIME/ORANGE/RED thresholds. */
    s_fps = 60;
    reset_batch();
    DrawFPS(10, 10);
    flush_quads();
    CHECK(quad_total() == 5u); /* "60 FPS" minus space */
    v = verts();
    CHECK(v[0].r == 0 && v[0].g == 158 && v[0].b == 47 && v[0].a == 255); /* LIME */
    s_fps = 20;
    reset_batch();
    DrawFPS(10, 10);
    flush_quads();
    v = verts();
    CHECK(v[0].r == 255 && v[0].g == 161 && v[0].b == 0); /* ORANGE */
    s_fps = 10;
    reset_batch();
    DrawFPS(10, 10);
    flush_quads();
    v = verts();
    CHECK(v[0].r == 230 && v[0].g == 41 && v[0].b == 55); /* RED */
    s_fps = 60;

    /* Zero/stale font handles fall back to the default font. */
    Font zero;
    memset(&zero, 0, sizeof(zero));
    reset_batch();
    DrawTextEx(zero, "A", (Vector2){ 0.0f, 0.0f }, 32.0f, 0.0f, WHITE);
    flush_quads();
    CHECK(quad_total() == 1u);
    Font stale = def;
    stale.texture.id = 0xDEAD0001u;
    reset_batch();
    DrawTextEx(stale, "A", (Vector2){ 0.0f, 0.0f }, 32.0f, 0.0f, WHITE);
    flush_quads();
    CHECK(quad_total() == 1u);

    /* TextFormat. */
    CHECK(strcmp(TextFormat("%2i FPS", 60), "60 FPS") == 0);
    CHECK(strcmp(TextFormat("%s=%d", "x", 7), "x=7") == 0);

    /* Multi-page font: runs split on page changes and keep draw order. */
    int cps[26];
    for (int i = 0; i < 26; i++) cps[i] = 'A' + i;
    V2dFontData *mp = v2d_font_build(v2d_default_font_ttf, (int)v2d_default_font_ttf_size, 64,
                                     cps, 26, 4, 128, 8);
    CHECK(mp != NULL);
    Font mpfont;
    memset(&mpfont, 0, sizeof(mpfont));
    if (mp) {
        CHECK(mp->page_count >= 2);
        CHECK(v2d_font_upload_pages(mp, &ops) == 0);
        v2d_font_free_pages(mp);
        CHECK(v2d__font_register(mp, 0, &mpfont) >= 0);
        CHECK(IsFontValid(mpfont));
        reset_batch();
        DrawTextEx(mpfont, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", (Vector2){ 0.0f, 0.0f }, 64.0f, 0.0f,
                   WHITE);
        flush_quads();
        CHECK(v2d_batch_error(&s_batch) == 0);
        CHECK(quad_total() == 26u);
        /* Every run is MASK with the texture of the glyph's page; runs split on page change. */
        const V2dDrawCmd *cmds = v2d_batch_commands(&s_batch);
        uint32_t ncmd = v2d_batch_command_count(&s_batch);
        uint32_t expected_runs = 0;
        int prev_page = -1;
        for (int i = 0; i < 26; i++) {
            int gi = v2d_font_find_glyph(mp, 'A' + i);
            int page = mp->glyphs[gi].page;
            if (page != prev_page) expected_runs++;
            prev_page = page;
        }
        CHECK(ncmd == expected_runs);
        uint32_t vi = 0;
        uint32_t run = 0;
        prev_page = -1;
        for (int i = 0; i < 26; i++) {
            int gi = v2d_font_find_glyph(mp, 'A' + i);
            const V2dGlyph *g = &mp->glyphs[gi];
            if (g->page != prev_page) {
                CHECK(cmds[run].kind == V2D_CMD_RUN);
                CHECK(cmds[run].program == V2D_PROG_MASK);
                CHECK(cmds[run].u.run.texture == mp->page_handles[g->page]);
                prev_page = g->page;
                run++;
            }
            CHECK(vi < 26u);
            vi++;
        }
        CHECK(cmds[0].u.run.texture == mp->page_handles[0]);
        /* Multi-page glyph recs are page-0 only (zeroed for other pages). */
        for (int i = 0; i < mpfont.glyphCount; i++) {
            const V2dGlyph *g = &mp->glyphs[i];
            if (g->page == 0 && g->has_bitmap) CHECK(mpfont.recs[i].width > 0.0f);
            if (g->page > 0) CHECK(mpfont.recs[i].width == 0.0f && mpfont.recs[i].height == 0.0f);
        }

        /* Font atlas pages are A8; DrawTexturePro on Font.texture must use the mask
         * program and keep the tint (raylib draws glyph atlases through DrawTexturePro). */
        reset_batch();
        DrawTexturePro(mpfont.texture,
                       (Rectangle){ 0.0f, 0.0f, 16.0f, 16.0f },
                       (Rectangle){ 5.0f, 6.0f, 16.0f, 16.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 128, 0, 200 });
        flush_quads();
        {
            const V2dDrawCmd *c = v2d_batch_commands(&s_batch);
            CHECK(v2d_batch_command_count(&s_batch) == 1u);
            CHECK(c[0].kind == V2D_CMD_RUN && c[0].program == V2D_PROG_MASK);
            CHECK(c[0].u.run.texture == mpfont.texture.id);
            const V2dVertex *v = verts();
            CHECK(v[0].r == 200 && v[0].g == 100 && v[0].b == 0 && v[0].a == 200);
        }
        /* An RGBA texture keeps the rgba program even with the font loaded. */
        reset_batch();
        {
            Texture2D rgba_tex = { 0x4444u, 32, 32, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
            DrawTexturePro(rgba_tex, (Rectangle){ 0.0f, 0.0f, 32.0f, 32.0f },
                           (Rectangle){ 0.0f, 0.0f, 32.0f, 32.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
            flush_quads();
            const V2dDrawCmd *c = v2d_batch_commands(&s_batch);
            CHECK(v2d_batch_command_count(&s_batch) == 1u);
            CHECK(c[0].kind == V2D_CMD_RUN && c[0].program == V2D_PROG_RGBA);
            CHECK(c[0].u.run.texture == 0x4444u);
        }

        /* Unload the non-default font: all its pages are destroyed, handle goes stale. */
        int mp_pages = mp->page_count;
        s_pages_destroyed = 0;
        UnloadFont(mpfont);
        CHECK(s_pages_destroyed == mp_pages);
        void *dummy = NULL;
        (void)dummy;
        CHECK(v2d__font_data_for(&mpfont) == NULL);
    }

    /* Force-unloading the default font is rejected; shutdown cleans everything. */
    s_pages_destroyed = 0;
    UnloadFont(def);
    CHECK(s_pages_destroyed == 0);
    CHECK(IsFontValid(def));

    uint32_t fonts = 0, glyphs = 0, pages = 0, bytes = 0;
    v2d__font_stats(&fonts, &glyphs, &pages, &bytes);
    CHECK(fonts == 1u);
    CHECK(glyphs == 95u);
    CHECK(pages == 1u);
    CHECK(bytes == 1024u * 1024u);

    v2d__font_shutdown_all();
    v2d__font_stats(&fonts, &glyphs, &pages, &bytes);
    CHECK(fonts == 0u && glyphs == 0u && pages == 0u && bytes == 0u);
    CHECK(s_pages_destroyed == 1);

    /* LoadFontEx / LoadFont / LoadFontFromMemory semantics. */
    s_default = v2d__font_load_memory(".ttf", v2d_default_font_ttf,
                                      (int)v2d_default_font_ttf_size, 32, NULL, 0, 1,
                                      "test-default2");
    CHECK(IsFontValid(s_default));
    Font f1 = LoadFontEx("x.ttf", 32, NULL, 0);
    CHECK(IsFontValid(f1) && f1.baseSize == 32 && f1.glyphCount == 95);
    CHECK(f1.texture.id != s_default.texture.id);
    const int sub[] = { 65, 66, 0x2603 };
    Font f2 = LoadFontEx("x.ttf", 16, sub, 3);
    CHECK(IsFontValid(f2) && f2.baseSize == 16 && f2.glyphCount == 2);
    CHECK(f2.glyphs[0].value == 65 && f2.glyphs[1].value == 66);
    Font f3 = LoadFont("x.ttf");
    CHECK(IsFontValid(f3) && f3.baseSize == 32 && f3.glyphCount == 95);
    UnloadFont(f1);
    UnloadFont(f2);
    UnloadFont(f3);

    Font fOther = LoadFont("x.png");
    CHECK(fOther.texture.id == s_default.texture.id);
    Font fMissing = LoadFontEx("missing.ttf", 32, NULL, 0);
    CHECK(fMissing.texture.id == s_default.texture.id);
    s_fail_read = 1;
    Font fReadFail = LoadFontEx("x.ttf", 32, NULL, 0);
    CHECK(fReadFail.texture.id == s_default.texture.id);
    s_fail_read = 0;
    static const unsigned char junk[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    Font fBad = LoadFontFromMemory(".ttf", junk, (int)sizeof(junk), 32, NULL, 0);
    CHECK(fBad.texture.id == s_default.texture.id);

    v2d__font_shutdown_all();

    if (s_failures) {
        fprintf(stderr, "test_text: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_text: ok\n");
    return 0;
}
