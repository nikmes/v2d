#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "v2d.h"
#include "v2d_batch.h"
#include "v2d_builtin_font.h"
#include "v2d_cubemap.h"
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

#define CHECK_NEAR(a, b, tol) CHECK(fabsf((float)(a) - (float)(b)) <= (tol))

void TraceLog(int logLevel, const char *text, ...)
{
    (void)logLevel;
    (void)text;
}

/* ---- fake file system / save capture ---- */
static unsigned char s_saved_text[65536];
static int s_saved_text_len;
static int s_save_text_calls;
static int s_save_text_fail;

bool SaveFileText(const char *fileName, const char *text)
{
    (void)fileName;
    s_save_text_calls++;
    if (s_save_text_fail || !text) return false;
    size_t n = strlen(text);
    if (n >= sizeof(s_saved_text)) n = sizeof(s_saved_text) - 1;
    memcpy(s_saved_text, text, n);
    s_saved_text[n] = '\0';
    s_saved_text_len = (int)n;
    return true;
}

static unsigned char s_raw_file[64];
static int s_raw_file_size;
static unsigned char s_gif_file[512];
static int s_gif_file_size;
static int s_raw_header_bytes = 2;

unsigned char *LoadFileData(const char *fileName, int *dataSize)
{
    if (dataSize) *dataSize = 0;
    if (!fileName) return NULL;
    const unsigned char *src = NULL;
    int size = 0;
    if (strcmp(fileName, "raw.bin") == 0) {
        src = s_raw_file;
        size = s_raw_file_size;
    } else if (strcmp(fileName, "anim3.gif") == 0) {
        src = s_gif_file;
        size = s_gif_file_size;
    } else if (strcmp(fileName, "font.ttf") == 0) {
        src = v2d_default_font_ttf;
        size = (int)v2d_default_font_ttf_size;
    } else if (strcmp(fileName, "missing.bin") == 0) {
        return NULL;
    } else if (strlen(fileName) > 8 && strcmp(fileName + strlen(fileName) - 8, "anim.gif") == 0) {
        src = s_gif_file;
        size = s_gif_file_size;
    } else {
        return NULL;
    }
    unsigned char *copy = (unsigned char *)malloc((size_t)size);
    if (!copy) return NULL;
    memcpy(copy, src, (size_t)size);
    if (dataSize) *dataSize = size;
    return copy;
}

void UnloadFileData(unsigned char *data)
{
    free(data);
}

/* ---- font page provider ---- */
static int s_pages_created;
static int s_pages_destroyed;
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

static Font s_default;
Font GetFontDefault(void)
{
    return s_default;
}

int GetFPS(void)
{
    return 60;
}

/* Shapes white-texture provider stub (host has no platform texture layer). */
Texture2D LoadTextureFromImage(Image image)
{
    Texture2D t;
    memset(&t, 0, sizeof(t));
    t.id = 0x22220001u;
    t.width = image.width;
    t.height = image.height;
    t.mipmaps = 1;
    t.format = image.format;
    return t;
}

/* ---- batch harness ---- */
static uint8_t s_vmem[256 * 1024];
static uint8_t s_cmem[8192];
static V2dBatch s_batch;

static void reset_batch(void)
{
    memset(s_vmem, 0, sizeof(s_vmem));
    memset(s_cmem, 0, sizeof(s_cmem));
    v2d_batch_init(&s_batch, s_vmem, sizeof(s_vmem), s_cmem, sizeof(s_cmem), 960, 544);
    v2d__draw_set_batch(&s_batch);
    v2d__draw_set_blend(V2D_BLEND_ALPHA);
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

static Color get_px(Image im, int x, int y)
{
    return GetImageColor(im, x, y);
}

static void test_shapes_texture(void)
{
    reset_batch();
    Texture2D def = GetShapesTexture();
    CHECK(def.id != 0u && def.width == 1 && def.height == 1);
    Rectangle rec = GetShapesTextureRectangle();
    CHECK(rec.x == 0.0f && rec.y == 0.0f && rec.width == 1.0f && rec.height == 1.0f);
    DrawRectangle(10, 20, 30, 40, WHITE);
    v2d_batch_flush(&s_batch);
    const V2dDrawCmd *c = v2d_batch_commands(&s_batch);
    CHECK(v2d_batch_command_count(&s_batch) == 1u);
    CHECK(c[0].program == V2D_PROG_SOLID);

    /* Custom texture + rect routes through the textured program with mapped UVs. */
    SetShapesTexture((Texture2D){ 0x33330001u, 4, 2, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 },
                     (Rectangle){ 1.0f, 0.0f, 2.0f, 1.0f });
    Texture2D st = GetShapesTexture();
    CHECK(st.id == 0x33330001u && st.width == 4 && st.height == 2);
    rec = GetShapesTextureRectangle();
    CHECK(rec.x == 1.0f && rec.y == 0.0f && rec.width == 2.0f && rec.height == 1.0f);
    reset_batch();
    DrawRectangle(10, 20, 30, 40, WHITE);
    v2d_batch_flush(&s_batch);
    c = v2d_batch_commands(&s_batch);
    CHECK(v2d_batch_command_count(&s_batch) == 1u);
    CHECK(c[0].program == V2D_PROG_RGBA);
    CHECK(c[0].u.run.texture == 0x33330001u);
    const V2dVertex *v = verts();
    CHECK(v[0].u == v2d_f16_from_float(1.0f / 4.0f));
    CHECK(v[1].u == v2d_f16_from_float(3.0f / 4.0f));
    CHECK(v[2].u == v2d_f16_from_float(1.0f / 4.0f));
    CHECK(v[0].v == v2d_f16_from_float(0.0f));
    CHECK(v[2].v == v2d_f16_from_float(1.0f / 2.0f));

    /* Curved shapes also use the custom texture. */
    reset_batch();
    DrawCircle(50, 50, 20, WHITE);
    v2d_batch_flush(&s_batch);
    c = v2d_batch_commands(&s_batch);
    CHECK(v2d_batch_command_count(&s_batch) >= 1u);
    CHECK(c[0].program == V2D_PROG_RGBA && c[0].u.run.texture == 0x33330001u);
    CHECK(quad_total() > 0u);

    /* Invalid texture/rect resets to the default solid white texture. */
    SetShapesTexture((Texture2D){ 0 }, (Rectangle){ 0, 0, 0, 0 });
    Texture2D def2 = GetShapesTexture();
    CHECK(def2.id != 0u && def2.width == 1 && def2.height == 1);
    rec = GetShapesTextureRectangle();
    CHECK(rec.x == 0.0f && rec.y == 0.0f && rec.width == 1.0f && rec.height == 1.0f);
    reset_batch();
    DrawRectangle(0, 0, 5, 5, WHITE);
    v2d_batch_flush(&s_batch);
    CHECK(v2d_batch_commands(&s_batch)[0].program == V2D_PROG_SOLID);
}

static void test_font_data(void)
{
    int count = 0;
    GlyphInfo *glyphs = LoadFontData(v2d_default_font_ttf, (int)v2d_default_font_ttf_size,
                                     16, NULL, 0, FONT_DEFAULT, &count);
    CHECK(glyphs != NULL && count == 95);
    if (!glyphs) return;
    CHECK(glyphs[0].value == 32);
    CHECK(glyphs[0].image.data != NULL && glyphs[0].image.width > 0 && glyphs[0].image.height == 16);
    int idxA = -1;
    for (int i = 0; i < count; i++) {
        if (glyphs[i].value == 'A') { idxA = i; break; }
    }
    CHECK(idxA >= 0);
    if (idxA >= 0) {
        CHECK(glyphs[idxA].image.data != NULL);
        CHECK(glyphs[idxA].image.width > 0 && glyphs[idxA].image.height > 0);
        CHECK(glyphs[idxA].image.format == PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
        CHECK(glyphs[idxA].advanceX > 0);
    }

    /* FONT_BITMAP: only 0 / 255 pixels. */
    int bcount = 0;
    GlyphInfo *bg = LoadFontData(v2d_default_font_ttf, (int)v2d_default_font_ttf_size,
                                 16, NULL, 0, FONT_BITMAP, &bcount);
    CHECK(bg != NULL && bcount == 95);
    if (bg) {
        int ok = 1;
        for (int i = 0; i < bcount; i++) {
            if (!bg[i].image.data) continue;
            unsigned char *p = (unsigned char *)bg[i].image.data;
            for (int k = 0; k < bg[i].image.width * bg[i].image.height; k++) {
                if (p[k] != 0 && p[k] != 255) ok = 0;
            }
        }
        CHECK(ok);
        UnloadFontData(bg, bcount);
    }

    /* FONT_SDF produces padded coverage images. */
    int scount = 0;
    GlyphInfo *sg = LoadFontData(v2d_default_font_ttf, (int)v2d_default_font_ttf_size,
                                 16, NULL, 0, FONT_SDF, &scount);
    CHECK(sg != NULL && scount == 95);
    if (sg) UnloadFontData(sg, scount);

    /* Codepoint subset only stores found glyphs. */
    const int cps[2] = { 'A', 'B' };
    int subcount = 0;
    GlyphInfo *sub = LoadFontData(v2d_default_font_ttf, (int)v2d_default_font_ttf_size,
                                  24, cps, 2, FONT_DEFAULT, &subcount);
    CHECK(sub != NULL && subcount == 2);
    if (sub) {
        CHECK(sub[0].value == 'A' && sub[1].value == 'B');
        UnloadFontData(sub, subcount);
    }

    /* Atlas: packMethod 0 (row packing) + GRAY_ALPHA + 3x3 white corner. */
    Rectangle *recs = NULL;
    Image atlas = GenImageFontAtlas(glyphs, &recs, count, 16, 4, 0);
    CHECK(atlas.data != NULL && atlas.width > 0 && atlas.height > 0);
    CHECK(atlas.format == PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA);
    CHECK(recs != NULL);
    if (atlas.data && recs && idxA >= 0) {
        CHECK(recs[idxA].width == (float)glyphs[idxA].image.width);
        CHECK(recs[idxA].height == (float)glyphs[idxA].image.height);
        CHECK(recs[idxA].x >= 0 && recs[idxA].y >= 0);
        CHECK(recs[idxA].x + recs[idxA].width <= (float)atlas.width);
        CHECK(recs[idxA].y + recs[idxA].height <= (float)atlas.height);
        int both_nonzero = 0;
        int gw = glyphs[idxA].image.width, gh = glyphs[idxA].image.height;
        const unsigned char *gp = (const unsigned char *)glyphs[idxA].image.data;
        const unsigned char *ap = (const unsigned char *)atlas.data;
        for (int y = 0; y < gh; y++) {
            for (int x = 0; x < gw; x++) {
                int ax = (int)recs[idxA].x + x;
                int ay = (int)recs[idxA].y + y;
                unsigned char g = gp[y * gw + x];
                unsigned char ga = ap[((size_t)ay * atlas.width + ax) * 2 + 1];
                unsigned char gr = ap[((size_t)ay * atlas.width + ax) * 2];
                if (ga != g || gr != 255) { both_nonzero = -1; break; }
            }
            if (both_nonzero < 0) break;
        }
        CHECK(both_nonzero == 0);
        /* 3x3 white block bottom-right: gray = 255, alpha = 255. */
        for (int y = atlas.height - 3; y < atlas.height; y++) {
            for (int x = atlas.width - 3; x < atlas.width; x++) {
                const unsigned char *p = (const unsigned char *)atlas.data +
                    ((size_t)y * atlas.width + x) * 2;
                CHECK(p[0] == 255 && p[1] == 255);
            }
        }
    }
    free(recs);
    UnloadImage(atlas);

    recs = NULL;
    Image atlas1 = GenImageFontAtlas(glyphs, &recs, count, 16, 4, 1);
    CHECK(atlas1.data != NULL && recs != NULL);
    if (atlas1.data && recs) {
        CHECK(recs[idxA].x >= 0 && recs[idxA].y >= 0);
        CHECK(recs[idxA].x + recs[idxA].width <= (float)atlas1.width);
        CHECK(recs[idxA].y + recs[idxA].height <= (float)atlas1.height);
        CHECK(atlas1.format == PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA);
    }
    free(recs);
    UnloadImage(atlas1);

    UnloadFontData(glyphs, count);
}

static void test_font_from_image(void)
{
    /* XNA style: 32x24 magenta with two rows of 12x8 white glyph boxes. */
    Color bg = MAGENTA;
    Image img = GenImageColor(32, 32, bg);
    CHECK(img.data != NULL);
    for (int row = 0; row < 2; row++) {
        for (int col = 0; col < 2; col++) {
            int x0 = 4 + col * 12;
            int y0 = 4 + row * 12;
            ImageDrawRectangle(&img, x0, y0, 8, 8, WHITE);
        }
    }
    Font f = LoadFontFromImage(img, bg, 'A');
    CHECK(f.texture.id != 0u);
    CHECK(f.baseSize == 8);
    CHECK(f.glyphCount == 4);
    CHECK(f.glyphs != NULL && f.recs != NULL);
    if (f.glyphCount == 4) {
        CHECK(f.glyphs[0].value == 'A' && f.glyphs[3].value == 'D');
        CHECK(f.glyphs[0].offsetX == 0 && f.glyphs[0].offsetY == 0 && f.glyphs[0].advanceX == 0);
        CHECK(f.recs[0].width == 8.0f && f.recs[0].height == 8.0f);
        CHECK(f.glyphs[0].image.data != NULL && f.glyphs[0].image.format == PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA);
        reset_batch();
        DrawTextEx(f, "AB", (Vector2){ 0, 0 }, 8.0f, 0.0f, WHITE);
        v2d_batch_flush(&s_batch);
        CHECK(quad_total() == 2u);
        const V2dDrawCmd *c = v2d_batch_commands(&s_batch);
        CHECK(c[0].program == V2D_PROG_MASK);
    }
    int before = s_pages_destroyed;
    UnloadFont(f);
    CHECK(s_pages_destroyed == before + 1);
    UnloadImage(img);
}

static void test_image_text(void)
{
    Image im = ImageText("AB", 32, WHITE);
    CHECK(im.data != NULL && im.format == PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    Vector2 m = MeasureTextEx(s_default, "AB", 32.0f, 1.0f);
    CHECK(im.width == (int)m.x && im.height == 32);
    int bright = 0;
    for (int y = 0; y < im.height; y++) {
        for (int x = 0; x < im.width; x++) {
            Color c = get_px(im, x, y);
            if (c.a > 200) {
                bright++;
                CHECK(c.r > 200 && c.g > 200 && c.b > 200);
            }
        }
    }
    CHECK(bright > 5);
    UnloadImage(im);

    /* Scaling to a different fontSize multiplies the base-size image size. */
    Image big = ImageTextEx(s_default, "AB", 64.0f, 2.0f, WHITE);
    CHECK(big.data != NULL);
    CHECK(big.width >= im.width * 1 && big.height == 64);
    UnloadImage(big);

    /* GenImageText is a raw byte copy into a grayscale image. */
    Image gt = GenImageText(4, 2, "ABC");
    CHECK(gt.data != NULL && gt.format == PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
    CHECK(((unsigned char *)gt.data)[0] == 'A' && ((unsigned char *)gt.data)[1] == 'B' &&
          ((unsigned char *)gt.data)[2] == 'C' && ((unsigned char *)gt.data)[3] == 0);
    UnloadImage(gt);

    /* Draw text into an image (plain and rotated). */
    Image dst = GenImageColor(80, 80, BLANK);
    ImageDrawText(&dst, "A", 2, 0, 32, RED);
    int nonblank = 0;
    for (int y = 0; y < dst.height; y++) {
        for (int x = 0; x < dst.width; x++) {
            Color c = get_px(dst, x, y);
            if (c.a > 0) {
                nonblank++;
                CHECK(c.r > 100 && c.g < 80);
            }
        }
    }
    CHECK(nonblank > 5);
    Image packed = ImageCopy(dst);
    Image blank = GenImageColor(80, 80, BLANK);
    ImageDrawTextPro(&blank, s_default, "A", (Vector2){ 60, 10 }, (Vector2){ 0, 0 }, 45.0f,
                     32.0f, 0.0f, WHITE);
    int rotated_nonblank = 0;
    for (int i = 0; i < 80 * 80; i++) {
        if (((unsigned char *)blank.data)[i * 4 + 3] > 0) rotated_nonblank++;
    }
    CHECK(rotated_nonblank > 5);
    UnloadImage(packed);
    UnloadImage(blank);
    UnloadImage(dst);
}

static void test_image_loading(void)
{
    /* Raw 4x2 RGBA with a 2-byte header. */
    s_raw_header_bytes = 2;
    for (int i = 0; i < 32; i++) s_raw_file[2 + i] = (unsigned char)(i * 7 + 1);
    s_raw_file[0] = 0xAA;
    s_raw_file[1] = 0xBB;
    s_raw_file_size = 2 + 32;
    Image raw = LoadImageRaw("raw.bin", 4, 2, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 2);
    CHECK(raw.data != NULL && raw.width == 4 && raw.height == 2);
    if (raw.data) {
        const unsigned char *p = (const unsigned char *)raw.data;
        for (int i = 0; i < 32; i++) CHECK(p[i] == (unsigned char)(i * 7 + 1));
        UnloadImage(raw);
    }
    Image bad = LoadImageRaw("raw.bin", 4, 2, PIXELFORMAT_UNCOMPRESSED_R32, 2);
    CHECK(bad.data == NULL);
    Image toosmall = LoadImageRaw("raw.bin", 16, 16, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 2);
    CHECK(toosmall.data == NULL);

    /* Animated GIF fixture (3 frames, 8x8 RGBA). */
    FILE *f = fopen(V2D_FIXTURE_DIR "/anim3.gif", "rb");
    CHECK(f != NULL);
    if (f) {
        s_gif_file_size = (int)fread(s_gif_file, 1, sizeof(s_gif_file), f);
        fclose(f);
    }
    CHECK(s_gif_file_size > 0);
    int frames = 0;
    Image gif = LoadImageAnim("anim3.gif", &frames);
    CHECK(frames == 3);
    CHECK(gif.data != NULL && gif.width == 8 && gif.height == 8);
    CHECK(gif.format == PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if (gif.data) {
        unsigned char *p = (unsigned char *)gif.data;
        /* Three frames stacked; frame 0 and 1 differ in the (7,7) background colour. */
        unsigned char *f0 = p + (7 * 8 + 7) * 4;
        unsigned char *f1 = p + 8 * 8 * 4 + (7 * 8 + 7) * 4;
        unsigned char *f2 = p + 8 * 8 * 4 * 2 + (7 * 8 + 7) * 4;
        CHECK(!(f0[0] == f1[0] && f0[1] == f1[1] && f0[2] == f1[2]));
        CHECK(!(f1[0] == f2[0] && f1[1] == f2[1] && f1[2] == f2[2]));
        UnloadImage(gif);
    }
    frames = 0;
    Image gif2 = LoadImageAnimFromMemory(".gif", s_gif_file, s_gif_file_size, &frames);
    CHECK(frames == 3 && gif2.data != NULL && gif2.width == 8);
    if (gif2.data) UnloadImage(gif2);
    frames = 0;
    Image nonanim = LoadImageAnimFromMemory(".png", (const unsigned char *)"x", 1, &frames);
    CHECK(frames == 1);
    if (nonanim.data) UnloadImage(nonanim);
}

static void test_filters(void)
{
    /* Kernel convolution identity + edge-repeat box kernel. */
    Image im = GenImageColor(3, 3, BLACK);
    SetPixelColor((unsigned char *)im.data + (1 * 3 + 1) * 4, WHITE, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const float ident[9] = { 0, 0, 0, 0, 1, 0, 0, 0, 0 };
    Image copy = ImageCopy(im);
    ImageKernelConvolution(&im, ident, 9);
    for (int i = 0; i < 9 * 4; i++) CHECK(((unsigned char *)im.data)[i] == ((unsigned char *)copy.data)[i]);
    const float box[9] = { 1.0f / 9, 1.0f / 9, 1.0f / 9, 1.0f / 9, 1.0f / 9, 1.0f / 9,
                           1.0f / 9, 1.0f / 9, 1.0f / 9 };
    ImageKernelConvolution(&im, box, 9);
    Color c = get_px(im, 1, 1);
    CHECK(c.r > 20 && c.r < 40); /* 255/9 = 28 */
    CHECK(c.a == 255);
    Image badkernel = ImageCopy(copy);
    const float k2[2] = { 1, 0 };
    ImageKernelConvolution(&badkernel, k2, 2);
    for (int i = 0; i < 9 * 4; i++) CHECK(((unsigned char *)badkernel.data)[i] == ((unsigned char *)copy.data)[i]);
    UnloadImage(badkernel);
    UnloadImage(copy);
    UnloadImage(im);

    /* Gaussian blur: uniform image stays close; impulse spreads. */
    Image u = GenImageColor(5, 5, (Color){ 100, 50, 25, 255 });
    ImageBlurGaussian(&u, 1);
    Color uc = get_px(u, 2, 2);
    CHECK(abs((int)uc.r - 100) <= 1 && abs((int)uc.g - 50) <= 1 && abs((int)uc.b - 25) <= 1);
    CHECK(uc.a == 255);
    UnloadImage(u);
    Image imp = GenImageColor(5, 5, (Color){ 0, 0, 0, 255 });
    SetPixelColor((unsigned char *)imp.data + (2 * 5 + 2) * 4, WHITE, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageBlurGaussian(&imp, 1);
    Color ic = get_px(imp, 2, 2);
    Color nb = get_px(imp, 2, 1);
    CHECK(ic.r > 0 && ic.r < 255);
    CHECK(nb.r > 0);
    UnloadImage(imp);

    /* Dither into R5G6B5 and unsupported bpp leaves image unchanged. */
    Image d = GenImageColor(2, 2, (Color){ 100, 150, 200, 255 });
    ImageDither(&d, 5, 6, 5, 0);
    CHECK(d.format == PIXELFORMAT_UNCOMPRESSED_R5G6B5);
    Color dc = get_px(d, 0, 0);
    CHECK(dc.r == ((100 >> 3) * 255 / 31));
    CHECK(dc.g == ((150 >> 2) * 255 / 63));
    CHECK(dc.b == ((200 >> 3) * 255 / 31));
    UnloadImage(d);
    Image u2 = GenImageColor(2, 2, RED);
    int fmt_before = u2.format;
    unsigned char first_before = ((unsigned char *)u2.data)[0];
    ImageDither(&u2, 3, 3, 3, 3);
    CHECK(u2.format == fmt_before && ((unsigned char *)u2.data)[0] == first_before);
    UnloadImage(u2);

    /* ExportImageAsCode text format. */
    Image ec = GenImageColor(2, 2, (Color){ 1, 2, 3, 4 });
    s_save_text_calls = 0;
    CHECK(ExportImageAsCode(ec, "img.png"));
    CHECK(s_save_text_calls == 1);
    CHECK(strstr((char *)s_saved_text, "ImageAsCode exporter v1.0") != NULL);
    CHECK(strstr((char *)s_saved_text, "IMG_WIDTH    2") != NULL);
    CHECK(strstr((char *)s_saved_text, "IMG_HEIGHT   2") != NULL);
    CHECK(strstr((char *)s_saved_text, "IMG_FORMAT   7") != NULL);
    CHECK(strstr((char *)s_saved_text, "static unsigned char IMG_DATA[16]") != NULL);
    CHECK(strstr((char *)s_saved_text, "0x1, 0x2, 0x3, 0x4") != NULL);
    s_save_text_fail = 1;
    CHECK(!ExportImageAsCode(ec, "img.png"));
    s_save_text_fail = 0;
    UnloadImage(ec);
}

static void test_cubemap_layout(void)
{
    int layout = -1, size = 0;
    CHECK(v2d__cubemap_resolve_layout(16, 96, CUBEMAP_LAYOUT_AUTO_DETECT, &layout, &size) == 0);
    CHECK(layout == CUBEMAP_LAYOUT_LINE_VERTICAL && size == 16);
    CHECK(v2d__cubemap_resolve_layout(96, 16, CUBEMAP_LAYOUT_AUTO_DETECT, &layout, &size) == 0);
    CHECK(layout == CUBEMAP_LAYOUT_LINE_HORIZONTAL && size == 16);
    CHECK(v2d__cubemap_resolve_layout(48, 64, CUBEMAP_LAYOUT_AUTO_DETECT, &layout, &size) == 0);
    CHECK(layout == CUBEMAP_LAYOUT_CROSS_THREE_BY_FOUR && size == 16);
    CHECK(v2d__cubemap_resolve_layout(64, 48, CUBEMAP_LAYOUT_AUTO_DETECT, &layout, &size) == 0);
    CHECK(layout == CUBEMAP_LAYOUT_CROSS_FOUR_BY_THREE && size == 16);
    CHECK(v2d__cubemap_resolve_layout(64, 32, CUBEMAP_LAYOUT_AUTO_DETECT, &layout, &size) == 0);
    CHECK(layout == CUBEMAP_LAYOUT_PANORAMA && size == 16);
    CHECK(v2d__cubemap_resolve_layout(20, 20, CUBEMAP_LAYOUT_AUTO_DETECT, &layout, &size) != 0);

    /* Horizontal strip with 6 distinct face colours -> faces in order +X..-Z. */
    static const Color cols[6] = {
        { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 },
        { 255, 255, 0, 255 }, { 255, 0, 255, 255 }, { 0, 255, 255, 255 }
    };
    Image strip = GenImageColor(96, 16, BLACK);
    for (int f = 0; f < 6; f++) {
        ImageDrawRectangle(&strip, f * 16, 0, 16, 16, cols[f]);
    }
    Image faces = v2d__cubemap_build_faces(strip, CUBEMAP_LAYOUT_AUTO_DETECT, &size);
    CHECK(faces.data != NULL && size == 16);
    CHECK(faces.width == 16 && faces.height == 96);
    if (faces.data) {
        for (int f = 0; f < 6; f++) {
            Color got = get_px(faces, 3, f * 16 + 5);
            CHECK(got.r == cols[f].r && got.g == cols[f].g && got.b == cols[f].b);
        }
        UnloadImage(faces);
    }
    UnloadImage(strip);
}

int main(void)
{
    V2dFontTexOps ops = { NULL, fake_create_page, fake_destroy_page };
    v2d__font_set_ops(&ops);
    s_default = v2d__font_load_memory(".ttf", v2d_default_font_ttf,
                                      (int)v2d_default_font_ttf_size, 32, NULL, 0, 1,
                                      "test-default");
    CHECK(IsFontValid(s_default));
    CHECK(s_default.glyphs != NULL);
    int idxA = GetGlyphIndex(s_default, 'A');
    CHECK(idxA >= 0);
    if (idxA >= 0) {
        CHECK(s_default.glyphs[idxA].image.data != NULL);
        CHECK(s_default.glyphs[idxA].image.format == PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA);
        CHECK(s_default.glyphs[idxA].image.width > 0 && s_default.glyphs[idxA].image.height > 0);
    }

    test_shapes_texture();
    test_font_data();
    test_font_from_image();
    test_image_text();
    test_image_loading();
    test_filters();
    test_cubemap_layout();

    /* ExportFontAsCode on a small synthetic font (the default 1 MiB page export is
     * ~6 MB of hex text, too large for the 64 KiB capture buffer). */
    {
        static uint8_t gaA[8] = { 255, 200, 255, 100, 255, 50, 255, 0 };
        static uint8_t gaB[8] = { 255, 0, 255, 128, 255, 128, 255, 255 };
        Rectangle tiny_recs[2] = { { 0, 0, 2, 2 }, { 2, 0, 2, 2 } };
        GlyphInfo tiny_glyphs[2];
        memset(tiny_glyphs, 0, sizeof(tiny_glyphs));
        tiny_glyphs[0].value = 'A';
        tiny_glyphs[0].advanceX = 2;
        tiny_glyphs[0].image = (Image){ gaA, 2, 2, 1, PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA };
        tiny_glyphs[1].value = 'B';
        tiny_glyphs[1].advanceX = 2;
        tiny_glyphs[1].image = (Image){ gaB, 2, 2, 1, PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA };
        Font tiny;
        memset(&tiny, 0, sizeof(tiny));
        tiny.baseSize = 2;
        tiny.glyphCount = 2;
        tiny.glyphPadding = 0;
        tiny.texture = (Texture2D){ 0x44440001u, 4, 4, 1, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE };
        tiny.recs = tiny_recs;
        tiny.glyphs = tiny_glyphs;
        s_save_text_calls = 0;
        CHECK(ExportFontAsCode(tiny, "myfont.h"));
        CHECK(s_save_text_calls == 1);
        CHECK(strstr((char *)s_saved_text, "FontAsCode exporter v1.0") != NULL);
        CHECK(strstr((char *)s_saved_text, "fontRecs_") != NULL);
        CHECK(strstr((char *)s_saved_text, "fontGlyphs_") != NULL);
        CHECK(strstr((char *)s_saved_text, "fontImageData_") != NULL);
        CHECK(strstr((char *)s_saved_text, "LoadFont_") != NULL);
        CHECK(strstr((char *)s_saved_text, "Image imFont = { fontImageData_") != NULL);
        CHECK(strstr((char *)s_saved_text, "static unsigned char fontImageData_") != NULL);
    }
    {
        s_save_text_calls = 0;
        CHECK(ExportFontAsCode(s_default, "bigfont.h"));
        CHECK(s_save_text_calls == 1);
    }

    /* Custom shapes texture with a font page handle uses the mask program. */
    SetShapesTexture((Texture2D){ s_default.texture.id, 1024, 1024, 1,
                                  PIXELFORMAT_UNCOMPRESSED_GRAYSCALE },
                     (Rectangle){ 0, 0, 8, 8 });
    reset_batch();
    DrawRectangle(0, 0, 10, 10, WHITE);
    v2d_batch_flush(&s_batch);
    CHECK(v2d_batch_commands(&s_batch)[0].program == V2D_PROG_MASK);
    SetShapesTexture((Texture2D){ 0 }, (Rectangle){ 0, 0, 0, 0 });

    int destroyed_before = s_pages_destroyed;
    v2d__font_shutdown_all();
    CHECK(s_pages_destroyed > destroyed_before);

    if (s_failures) {
        fprintf(stderr, "test_2d_gaps: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_2d_gaps: ok\n");
    return 0;
}
