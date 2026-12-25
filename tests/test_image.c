#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "v2d_log.h"

#ifndef V2D_FIXTURE_DIR
#define V2D_FIXTURE_DIR "tests/fixtures"
#endif

static void fixture_path(char *out, size_t size, const char *name)
{
    snprintf(out, size, "%s/%s", V2D_FIXTURE_DIR, name);
}

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

/* Host file provider matching the weak reference in v2d_image.c. */
unsigned char *LoadFileData(const char *fileName, int *dataSize)
{
    if (dataSize) *dataSize = 0;
    if (!fileName || !dataSize) return NULL;
    FILE *f = fopen(fileName, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len <= 0) {
        fclose(f);
        return NULL;
    }
    unsigned char *data = (unsigned char *)malloc((size_t)len);
    if (!data) {
        fclose(f);
        return NULL;
    }
    if (fread(data, 1, (size_t)len, f) != (size_t)len) {
        free(data);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *dataSize = (int)len;
    return data;
}

void UnloadFileData(unsigned char *data)
{
    free(data);
}

void TraceLog(int logLevel, const char *text, ...)
{
    (void)logLevel;
    (void)text;
}

static const unsigned char k_rgba[12][4] = {
    { 255, 0, 0, 255 }, { 0, 255, 0, 128 }, { 0, 0, 255, 0 }, { 255, 255, 255, 255 },
    { 10, 20, 30, 255 }, { 40, 50, 60, 128 }, { 70, 80, 90, 64 }, { 100, 110, 120, 255 },
    { 0, 0, 0, 0 }, { 255, 255, 0, 255 }, { 0, 255, 255, 255 }, { 255, 0, 255, 255 },
};

static const unsigned char k_opaque[12][4] = {
    { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 }, { 255, 255, 255, 255 },
    { 10, 20, 30, 255 }, { 40, 50, 60, 255 }, { 70, 80, 90, 255 }, { 100, 110, 120, 255 },
    { 0, 0, 0, 255 }, { 255, 255, 0, 255 }, { 0, 255, 255, 255 }, { 255, 0, 255, 255 },
};

static void check_pixels(const Image *img, const unsigned char expected[12][4], int exact_alpha,
                         int tolerance)
{
    const unsigned char *p = (const unsigned char *)img->data;
    for (int i = 0; i < 12; i++) {
        int ok;
        if (tolerance <= 0) {
            ok = p[i * 4 + 0] == expected[i][0] && p[i * 4 + 1] == expected[i][1] &&
                 p[i * 4 + 2] == expected[i][2];
            if (exact_alpha) ok = ok && p[i * 4 + 3] == expected[i][3];
        } else {
            ok = abs((int)p[i * 4 + 0] - (int)expected[i][0]) <= tolerance &&
                 abs((int)p[i * 4 + 1] - (int)expected[i][1]) <= tolerance &&
                 abs((int)p[i * 4 + 2] - (int)expected[i][2]) <= tolerance;
            if (exact_alpha) ok = ok && p[i * 4 + 3] == expected[i][3];
        }
        if (!ok) {
            fprintf(stderr, "pixel %d: got %u,%u,%u,%u expected %u,%u,%u,%u\n", i,
                    p[i * 4 + 0], p[i * 4 + 1], p[i * 4 + 2], p[i * 4 + 3],
                    expected[i][0], expected[i][1], expected[i][2], expected[i][3]);
            s_failures++;
        }
    }
}

static void test_file(const char *name, const unsigned char expected[12][4], int exact_alpha,
                      int tolerance)
{
    char path[512];
    fixture_path(path, sizeof(path), name);
    Image img = LoadImage(path);
    CHECK(img.data != NULL);
    CHECK(img.width == 4 && img.height == 3);
    CHECK(img.mipmaps == 1);
    CHECK(img.format == PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    CHECK(IsImageValid(img));
    if (img.data && tolerance >= 0) check_pixels(&img, expected, exact_alpha, tolerance);
    UnloadImage(img);
}

static void test_memory(const char *name, const char *ext, const unsigned char expected[12][4],
                        int exact_alpha)
{
    int size = 0;
    char path[512];
    fixture_path(path, sizeof(path), name);
    unsigned char *data = LoadFileData(path, &size);
    CHECK(data != NULL && size > 0);
    Image img = LoadImageFromMemory(ext, data, size);
    CHECK(IsImageValid(img));
    if (img.data) check_pixels(&img, expected, exact_alpha, 0);
    UnloadImage(img);
    UnloadFileData(data);
}

int main(void)
{
    test_file("rgba4x3.png", k_rgba, 1, 0);
    test_file("rgba4x3.tga", k_rgba, 1, 0);
    test_file("opaque4x3.psd", k_opaque, 1, 0);
    test_file("opaque4x3.bmp", k_opaque, 1, 0);
    test_file("opaque4x3.gif", k_opaque, 1, 0);
    test_file("opaque4x3.jpg", k_opaque, 0, -1);

    test_memory("rgba4x3.png", ".png", k_rgba, 1);
    test_memory("opaque4x3.bmp", ".bmp", k_opaque, 1);

    /* Failures: empty, corrupt, missing file, bad memory args. */
    char path[512];
    fixture_path(path, sizeof(path), "corrupt.png");
    Image bad = LoadImage(path);
    CHECK(!IsImageValid(bad));
    CHECK(bad.data == NULL);
    UnloadImage(bad);
    fixture_path(path, sizeof(path), "empty.png");
    bad = LoadImage(path);
    CHECK(!IsImageValid(bad));
    fixture_path(path, sizeof(path), "does-not-exist.png");
    bad = LoadImage(path);
    CHECK(!IsImageValid(bad));
    bad = LoadImageFromMemory(".png", NULL, 0);
    CHECK(!IsImageValid(bad));
    bad = LoadImageFromMemory(".png", (const unsigned char *)"junk", 4);
    CHECK(!IsImageValid(bad));

    /* Straight alpha is preserved by the decoder (premultiply is at upload). */
    fixture_path(path, sizeof(path), "rgba4x3.png");
    Image img = LoadImage(path);
    const unsigned char *p = (const unsigned char *)img.data;
    CHECK(p[4 * 1 + 1] == 255 && p[4 * 1 + 3] == 128);
    UnloadImage(img);

    if (s_failures) {
        fprintf(stderr, "test_image: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_image: ok\n");
    return 0;
}
