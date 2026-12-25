#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "v2d.h"
#include "v2d_batch.h"
#include "v2d_draw.h"
#include "v2d_vertex.h"

#include <stdarg.h>
void TraceLog(int logLevel, const char *text, ...)
{
    (void)logLevel;
    (void)text;
}
void UnloadFileData(unsigned char *data)
{
    (void)data;
}
bool SaveFileData(const char *fileName, const void *data, int dataSize)
{
    (void)fileName;
    (void)data;
    (void)dataSize;
    return false;
}

Font GetFontDefault(void)
{
    Font f;
    memset(&f, 0, sizeof(f));
    return f;
}


static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

#define CHECK_NEAR(a, b, tol) CHECK(fabsf((float)(a) - (float)(b)) <= (tol))

static uint8_t s_vmem[256 * 1024];
static uint8_t s_cmem[8192];
static V2dBatch s_batch;

static void reset_batch(void)
{
    v2d_batch_init(&s_batch, s_vmem, sizeof(s_vmem), s_cmem, sizeof(s_cmem), 960, 544);
    v2d__draw_set_batch(&s_batch);
}

static uint32_t vertex_count(void)
{
    v2d_batch_flush(&s_batch);
    return v2d_ring_used(&s_batch.vertex_ring) / V2D_VERTEX_STRIDE;
}

static const V2dVertex *verts(void)
{
    return (const V2dVertex *)s_vmem;
}

static int near_px(int16_t sub, float px)
{
    float v = (float)sub / 16.0f;
    return fabsf(v - px) <= 0.1f;
}

static void test_shapes_and_camera(void)
{
    CHECK_NEAR(GetSplinePointLinear((Vector2){ 0, 0 }, (Vector2){ 10, 20 }, 0.25f).x, 2.5f, 1e-4f);
    Vector2 b = GetSplinePointBasis((Vector2){ 0, 0 }, (Vector2){ 0, 0 }, (Vector2){ 10, 0 },
                                    (Vector2){ 10, 0 }, 0.5f);
    CHECK_NEAR(b.x, 5.0f, 1e-3f);
    CHECK_NEAR(b.y, 0.0f, 1e-3f);
    Vector2 c = GetSplinePointCatmullRom((Vector2){ 0, 0 }, (Vector2){ 1, 0 }, (Vector2){ 2, 0 },
                                         (Vector2){ 3, 0 }, 0.0f);
    CHECK_NEAR(c.x, 1.0f, 1e-4f);
    c = GetSplinePointCatmullRom((Vector2){ 0, 0 }, (Vector2){ 1, 0 }, (Vector2){ 2, 0 },
                                 (Vector2){ 3, 0 }, 1.0f);
    CHECK_NEAR(c.x, 2.0f, 1e-4f);
    Vector2 q = GetSplinePointBezierQuadratic((Vector2){ 0, 0 }, (Vector2){ 5, 10 },
                                              (Vector2){ 10, 0 }, 0.5f);
    CHECK_NEAR(q.x, 5.0f, 1e-4f);
    CHECK_NEAR(q.y, 5.0f, 1e-4f);
    Vector2 cu = GetSplinePointBezierCubic((Vector2){ 0, 0 }, (Vector2){ 0, 10 },
                                           (Vector2){ 10, 10 }, (Vector2){ 10, 0 }, 0.5f);
    CHECK_NEAR(cu.x, 5.0f, 1e-4f);
    CHECK_NEAR(cu.y, 7.5f, 1e-4f);

    reset_batch();
    DrawLineBezier((Vector2){ 0, 0 }, (Vector2){ 100, 100 }, 2.0f, RED);
    CHECK(vertex_count() > 0);

    reset_batch();
    DrawLineDashed((Vector2){ 0, 0 }, (Vector2){ 100, 0 }, 10, 5, GREEN);
    uint32_t dash_verts = vertex_count();
    CHECK(dash_verts > 0);
    reset_batch();
    DrawLineDashed((Vector2){ 0, 0 }, (Vector2){ 5, 0 }, 10, 5, GREEN);
    CHECK(vertex_count() == 4);

    reset_batch();
    DrawRectangleRounded((Rectangle){ 10, 10, 100, 60 }, 0.5f, 8, BLUE);
    CHECK(vertex_count() > 0);

    reset_batch();
    DrawRectangleRoundedLines((Rectangle){ 10, 10, 100, 60 }, 0.5f, 8, WHITE);
    CHECK(vertex_count() > 0);

    reset_batch();
    DrawRectangleRoundedLinesEx((Rectangle){ 10, 10, 100, 60 }, 0.5f, 8, 4.0f, YELLOW);
    CHECK(vertex_count() > 0);

    Vector2 pts[4] = { { 0, 0 }, { 10, 0 }, { 20, 10 }, { 30, 10 } };
    reset_batch();
    DrawSplineLinear(pts, 4, 2.0f, RED);
    CHECK(vertex_count() > 0);
    reset_batch();
    DrawSplineBasis(pts, 4, 2.0f, RED);
    CHECK(vertex_count() > 0);
    reset_batch();
    DrawSplineCatmullRom(pts, 4, 2.0f, RED);
    CHECK(vertex_count() > 0);
    reset_batch();
    DrawSplineBezierQuadratic(pts, 3, 2.0f, RED);
    CHECK(vertex_count() > 0);
    reset_batch();
    DrawSplineBezierCubic(pts, 4, 2.0f, RED);
    CHECK(vertex_count() > 0);

    Camera2D cam = { { 0, 0 }, { 0, 0 }, 0.0f, 1.0f };
    Matrix m = GetCameraMatrix2D(cam);
    CHECK_NEAR(m.m0, 1.0f, 1e-5f);
    CHECK_NEAR(m.m5, 1.0f, 1e-5f);
    CHECK_NEAR(m.m15, 1.0f, 1e-5f);
    cam = (Camera2D){ { 10, 20 }, { 5, 5 }, 0.0f, 2.0f };
    m = GetCameraMatrix2D(cam);
    CHECK_NEAR(m.m0, 2.0f, 1e-5f);
    CHECK_NEAR(m.m5, 2.0f, 1e-5f);
    CHECK_NEAR(m.m12, 0.0f, 1e-4f);
    CHECK_NEAR(m.m13, 10.0f, 1e-4f);
}

static void test_color_random_mem(void)
{
    CHECK(ColorIsEqual((Color){ 1, 2, 3, 4 }, (Color){ 1, 2, 3, 4 }));
    CHECK(!ColorIsEqual((Color){ 1, 2, 3, 4 }, (Color){ 1, 2, 3, 5 }));
    Vector4 n = ColorNormalize((Color){ 255, 0, 128, 255 });
    CHECK_NEAR(n.x, 1.0f, 1e-5f);
    CHECK_NEAR(n.z, 128.0f / 255.0f, 1e-5f);
    Color back = ColorFromNormalized(n);
    CHECK(back.r == 255 && back.g == 0 && back.b == 128 && back.a == 255);
    CHECK(ColorToInt((Color){ 0x12, 0x34, 0x56, 0x78 }) == (int)0x12345678u);
    Color hex = GetColor(0x12345678u);
    CHECK(hex.r == 0x12 && hex.g == 0x34 && hex.b == 0x56 && hex.a == 0x78);
    CHECK(ColorTint((Color){ 200, 100, 50, 255 }, (Color){ 128, 255, 0, 255 }).r == 100);
    CHECK(ColorLerp((Color){ 0, 0, 0, 0 }, (Color){ 100, 200, 40, 255 }, 0.5f).r == 50);
    Color c = ColorContrast((Color){ 128, 128, 128, 255 }, 0.0f);
    CHECK(c.r == 127 || c.r == 128);
    Color ab = ColorAlphaBlend((Color){ 0, 0, 0, 255 }, (Color){ 255, 255, 255, 128 }, WHITE);
    CHECK(ab.a == 255 && ab.r > 120 && ab.r < 140);

    SetRandomSeed(1234);
    int a1 = GetRandomValue(5, 5);
    CHECK(a1 == 5);
    SetRandomSeed(1234);
    int v1[8];
    for (int i = 0; i < 8; i++) {
        v1[i] = GetRandomValue(10, 20);
        CHECK(v1[i] >= 10 && v1[i] <= 20);
    }
    SetRandomSeed(1234);
    for (int i = 0; i < 8; i++) CHECK(GetRandomValue(10, 20) == v1[i]);
    int *seq = LoadRandomSequence(10, 1, 10);
    CHECK(seq != NULL);
    int seen[11] = { 0 };
    for (int i = 0; i < 10; i++) {
        CHECK(seq[i] >= 1 && seq[i] <= 10);
        CHECK(!seen[seq[i]]);
        seen[seq[i]] = 1;
    }
    UnloadRandomSequence(seq);
    CHECK(LoadRandomSequence(11, 1, 10) == NULL);

    unsigned char *mem = (unsigned char *)MemAlloc(8);
    CHECK(mem != NULL);
    int zero = 1;
    for (int i = 0; i < 8; i++) if (mem[i] != 0) zero = 0;
    CHECK(zero);
    mem[0] = 42;
    mem = (unsigned char *)MemRealloc(mem, 16);
    CHECK(mem != NULL && mem[0] == 42);
    MemFree(mem);
}

static void test_path_and_text(void)
{
    CHECK(strcmp(GetFileExtension("a/b/file.PNG"), ".PNG") == 0);
    CHECK(GetFileExtension("file") == NULL);
    CHECK(strcmp(GetFileName("ux0:data/x/file.png"), "file.png") == 0);
    CHECK(strcmp(GetFileName("file.png"), "file.png") == 0);
    CHECK(strcmp(GetFileNameWithoutExt("ux0:data/x/file.png"), "file") == 0);
    CHECK(strcmp(GetDirectoryPath("ux0:data/x/file.png"), "ux0:data/x") == 0);
    CHECK(strcmp(GetDirectoryPath("file.png"), "./") == 0);
    CHECK(strcmp(GetDirectoryPath("/file.png"), "/") == 0);
    CHECK(IsFileExtension("file.png", ".png"));
    CHECK(IsFileExtension("file.PNG", "png"));
    CHECK(IsFileExtension("file.JPG", ".png;.jpg"));
    CHECK(!IsFileExtension("file.png", ".jpg"));
    CHECK(IsPathAbsolute("ux0:data/x"));
    CHECK(IsPathAbsolute("/x"));
    CHECK(!IsPathAbsolute("resources/x.png"));

    CHECK(TextLength("hello") == 5);
    CHECK(TextLength(NULL) == 0);
    char buf[32];
    CHECK(TextCopy(buf, "abc") == 3 && strcmp(buf, "abc") == 0);
    CHECK(strcmp(TextSubtext("hello world", 6, 5), "world") == 0);
    CHECK(strcmp(TextSubtext("hello", 3, 10), "lo") == 0);
    CHECK(strcmp(TextSubtext("hello", 9, 2), "") == 0);
    CHECK(TextFindIndex("hello", "ll") == 2);
    CHECK(TextFindIndex("hello", "z") == -1);
    CHECK(TextIsEqual("a", "a"));
    CHECK(!TextIsEqual("a", "b"));
    CHECK(strcmp(TextToUpper("aBc1"), "ABC1") == 0);
    CHECK(strcmp(TextToLower("AbC1"), "abc1") == 0);
    CHECK(strcmp(TextToPascal("hello_world"), "HelloWorld") == 0);
    CHECK(strcmp(TextToCamel("Hello_world"), "helloWorld") == 0);
    CHECK(strcmp(TextToSnake("HelloWorld"), "hello_world") == 0);
    CHECK(strcmp(TextToSnake("HTTPRequest"), "http_request") == 0);
    CHECK(strcmp(TextRemoveSpaces("a b  c"), "abc") == 0);
    CHECK(TextToInteger("-123abc") == -123);
    CHECK_NEAR(TextToFloat("12.5x"), 12.5f, 1e-5f);
    CHECK_NEAR(TextToFloat("-0.25"), -0.25f, 1e-5f);
    CHECK(strcmp(TextReplace("a-b-a", "a", "xy"), "xy-b-xy") == 0);
    char *ra = TextReplaceAlloc("a-b-a", "a", "xy");
    CHECK(ra && strcmp(ra, "xy-b-xy") == 0);
    MemFree(ra);
    CHECK(strcmp(TextReplaceBetween("x[old]y", "[", "]", "new"), "x[new]y") == 0);
    CHECK(strcmp(GetTextBetween("x[val]y", "[", "]"), "val") == 0);
    char *rb = TextReplaceBetweenAlloc("x[old]y", "[", "]", NULL);
    CHECK(rb && strcmp(rb, "x[]y") == 0);
    MemFree(rb);
    CHECK(strcmp(TextInsert("abc", "XY", 1), "aXYbc") == 0);
    char *ia = TextInsertAlloc("abc", "XY", 1);
    CHECK(ia && strcmp(ia, "aXYbc") == 0);
    MemFree(ia);
    char *parts[3] = { "a", "b", "c" };
    CHECK(strcmp(TextJoin(parts, 3, ","), "a,b,c") == 0);
    int count = 0;
    char **split = TextSplit("one,two,three", ',', &count);
    CHECK(count == 3 && strcmp(split[0], "one") == 0 && strcmp(split[2], "three") == 0);
    char linebuf[32] = "ab";
    int pos = 2;
    TextAppend(linebuf, "cd", &pos);
    CHECK(pos == 4 && strcmp(linebuf, "abcd") == 0);
    CHECK(strcmp(TextSubtext("abcdef", 2, 100), "cdef") == 0);

    int sz = 0;
    CHECK(GetCodepointNext("A", &sz) == 'A' && sz == 1);
    CHECK(GetCodepointNext("\xE2\x82\xAC", &sz) == 0x20AC && sz == 3);
    CHECK(GetCodepointNext("\xF0\x9F\x98\x80", &sz) == 0x1F600 && sz == 4);
    CHECK(GetCodepointCount("A\xE2\x82\xAC") == 2);
    const char *enc = CodepointToUTF8(0x20AC, &sz);
    CHECK(sz == 3 && (unsigned char)enc[0] == 0xE2);
    CHECK(GetCodepointPrevious("\xE2\x82\xAC" + 3, &sz) == 0x20AC && sz == 3);
    int cpcount = 0;
    int *cps = LoadCodepoints("A\xE2\x82\xAC", &cpcount);
    CHECK(cps && cpcount == 2 && cps[0] == 'A' && cps[1] == 0x20AC);
    UnloadCodepoints(cps);
    char *utf8 = LoadUTF8((int[]){ 'A', 0x20AC }, 2);
    CHECK(utf8 && strcmp(utf8, "A\xE2\x82\xAC") == 0);
    UnloadUTF8(utf8);
    int lc = 0;
    char **lines = LoadTextLines("a\nbb\n", &lc);
    CHECK(lc == 3 && strcmp(lines[0], "a") == 0 && strcmp(lines[1], "bb") == 0 &&
          strcmp(lines[2], "") == 0);
    UnloadTextLines(lines, lc);

    /* TextSplit limits: static 1023 bytes / 128 splits */
    char big[1100];
    memset(big, 'a', sizeof(big) - 1);
    big[sizeof(big) - 1] = '\0';
    split = TextSplit(big, ',', &count);
    CHECK(count == 1 && strlen(split[0]) == 1023);
}

static void test_atlas_and_sprites(void)
{
    V2dAtlas *a = v2d_atlas_create(64, 64, 2, 8);
    CHECK(a != NULL);
    V2dAtlasEntry e1, e2, e3;
    CHECK(v2d_atlas_add(a, 20, 20, &e1) == 1);
    CHECK(e1.x == 0 && e1.y == 0 && e1.w == 20 && e1.h == 20);
    CHECK(v2d_atlas_add(a, 20, 20, &e2) == 1);
    CHECK(e2.x == 22 && e2.y == 0);
    CHECK(v2d_atlas_add(a, 20, 20, &e3) == 1);
    CHECK(e3.x == 44 && e3.y == 0);
    /* Next entry wraps to row y = 22 (padding 2 between rows) */
    CHECK(v2d_atlas_add(a, 20, 20, &e3) == 1);
    CHECK(e3.x == 0 && e3.y == 22);
    CHECK(v2d_atlas_add(a, 100, 10, &e3) == 0);
    CHECK(v2d_atlas_finalize(a) == 4);
    CHECK(v2d_atlas_add(a, 1, 1, &e3) == 0);
    CHECK(v2d_atlas_count(a) == 4);
    const V2dAtlasEntry *ents = v2d_atlas_entries(a);
    CHECK(ents != NULL && ents[0].w == 20);
    v2d_atlas_free(a);

    V2dAtlas *small = v2d_atlas_create(16, 16, 0, 1);
    CHECK(small != NULL);
    CHECK(v2d_atlas_add(small, 8, 8, NULL) == 1);
    CHECK(v2d_atlas_add(small, 8, 8, NULL) == 0);
    v2d_atlas_free(small);
    CHECK(v2d_atlas_create(0, 10, 0, 1) == NULL);

    reset_batch();
    Texture2D tex = { 0 };
    tex.id = 0x10001u;
    tex.width = 32;
    tex.height = 32;
    V2dSprite sprites[2] = {
        { { 0, 0, 16, 16 }, { 50, 50 }, 0.0f, 1.0f, RED },
        { { 0, 0, 16, 16 }, { 100, 100 }, 90.0f, 2.0f, BLUE },
    };
    v2d_draw_sprites(tex, sprites, 2);
    CHECK(vertex_count() == 8);
    const V2dVertex *v = verts();
    CHECK(near_px(v[0].x, 42.0f) && near_px(v[0].y, 42.0f));
    CHECK(near_px(v[3].x, 58.0f) && near_px(v[3].y, 58.0f));
    /* Rotated 90 deg sprite: 32x32 centered at (100,100) */
    CHECK(near_px(v[4].x, 116.0f) && near_px(v[4].y, 84.0f));
    CHECK(near_px(v[7].x, 84.0f) && near_px(v[7].y, 116.0f));

    reset_batch();
    v2d_draw_sprites(tex, sprites, 0);
    CHECK(vertex_count() == 0);
    Texture2D bad = { 0 };
    v2d_draw_sprites(bad, sprites, 2);
    CHECK(vertex_count() == 0);

    V2dAtlas *big = v2d_atlas_create(1024, 1024, 0, 4);
    CHECK(big != NULL);
    V2dAtlasEntry ee;
    for (int i = 0; i < 4; i++) CHECK(v2d_atlas_add(big, 100, 100, &ee) == 1);
    CHECK(v2d_atlas_finalize(big) == 4);
    v2d_atlas_free(big);

}

static void test_last_error(void)
{
    const char *e = v2d_last_error();
    CHECK(e != NULL);
    CHECK(e[0] == '\0');
    Image bad = LoadImageFromMemory(".png", (const unsigned char *)"not an image", 12);
    CHECK(!IsImageValid(bad));
    e = v2d_last_error();
    CHECK(e != NULL && e[0] != '\0');
}

int main(void)
{
    test_shapes_and_camera();
    test_color_random_mem();
    test_path_and_text();
    test_atlas_and_sprites();
    test_last_error();
    if (s_failures) {
        fprintf(stderr, "test_helpers: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_helpers: ok\n");
    return 0;
}
