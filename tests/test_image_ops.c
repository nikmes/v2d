#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"
#include "v2d.h"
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


static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static unsigned char s_saved[65536];
static int s_saved_size;

bool SaveFileData(const char *fileName, const void *data, int dataSize)
{
    (void)fileName;
    if (dataSize < 0 || dataSize > (int)sizeof(s_saved)) return false;
    memcpy(s_saved, data, (size_t)dataSize);
    s_saved_size = dataSize;
    return true;
}

static void test_pixels(void)
{
    CHECK(GetPixelDataSize(10, 4, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) == 160);
    CHECK(GetPixelDataSize(10, 4, PIXELFORMAT_UNCOMPRESSED_R8G8B8) == 120);
    CHECK(GetPixelDataSize(10, 4, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE) == 40);
    CHECK(GetPixelDataSize(10, 4, PIXELFORMAT_UNCOMPRESSED_R5G6B5) == 80);
    CHECK(GetPixelDataSize(0, 4, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) == 0);

    unsigned char rgba[4];
    SetPixelColor(rgba, (Color){ 10, 20, 30, 40 }, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    Color c = GetPixelColor(rgba, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    CHECK(c.r == 10 && c.g == 20 && c.b == 30 && c.a == 40);

    unsigned char gray[2];
    SetPixelColor(gray, (Color){ 255, 0, 0, 255 }, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
    c = GetPixelColor(gray, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
    CHECK(c.r == c.g && c.g == c.b && c.r > 70 && c.r < 80 && c.a == 255);

    SetPixelColor(gray, (Color){ 255, 255, 255, 128 }, PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA);
    c = GetPixelColor(gray, PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA);
    CHECK(c.r == 255 && c.a == 128);

    unsigned char rgb[3];
    SetPixelColor(rgb, (Color){ 1, 2, 3, 255 }, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
    c = GetPixelColor(rgb, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
    CHECK(c.r == 1 && c.g == 2 && c.b == 3 && c.a == 255);

    unsigned char rgb565[2];
    SetPixelColor(rgb565, (Color){ 0, 255, 0, 255 }, PIXELFORMAT_UNCOMPRESSED_R5G6B5);
    c = GetPixelColor(rgb565, PIXELFORMAT_UNCOMPRESSED_R5G6B5);
    CHECK(c.g >= 250 && c.r == 0 && c.b == 0);

    unsigned char rgb4444[2];
    SetPixelColor(rgb4444, (Color){ 255, 255, 255, 255 }, PIXELFORMAT_UNCOMPRESSED_R4G4B4A4);
    c = GetPixelColor(rgb4444, PIXELFORMAT_UNCOMPRESSED_R4G4B4A4);
    CHECK(c.r == 255 && c.g == 255 && c.b == 255 && c.a == 255);

    unsigned char rgb5551[2];
    SetPixelColor(rgb5551, (Color){ 255, 0, 0, 0 }, PIXELFORMAT_UNCOMPRESSED_R5G5B5A1);
    c = GetPixelColor(rgb5551, PIXELFORMAT_UNCOMPRESSED_R5G5B5A1);
    CHECK(c.r == 255 && c.a == 0);
}

static void test_image_ops(void)
{
    Image img = GenImageColor(4, 4, (Color){ 10, 20, 30, 255 });
    CHECK(IsImageValid(img));

    Image copy = ImageCopy(img);
    CHECK(IsImageValid(copy) && copy.width == 4);
    CHECK(GetImageColor(copy, 3, 3).r == 10);

    Image sub = ImageFromImage(img, (Rectangle){ 1, 1, 2, 2 });
    CHECK(IsImageValid(sub) && sub.width == 2 && GetImageColor(sub, 0, 0).g == 20);
    UnloadImage(sub);
    CHECK(!IsImageValid(ImageFromImage(img, (Rectangle){ 3, 3, 4, 4 })));

    Image rgba = GenImageColor(2, 1, (Color){ 0, 0, 0, 0 });
    SetPixelColor((unsigned char *)rgba.data + 0, (Color){ 100, 50, 25, 255 },
                  PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    SetPixelColor((unsigned char *)rgba.data + 4, (Color){ 1, 2, 3, 200 },
                  PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    Image ch = ImageFromChannel(rgba, 0);
    CHECK(ch.data != NULL && ch.width == 2 && ch.format == PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
    CHECK(((unsigned char *)ch.data)[0] == 100);
    UnloadImage(ch);
    ch = ImageFromChannel(rgba, 3);
    CHECK(((unsigned char *)ch.data)[1] == 200);
    UnloadImage(ch);

    Image fmt = ImageCopy(rgba);
    ImageFormat(&fmt, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
    CHECK(fmt.format == PIXELFORMAT_UNCOMPRESSED_R8G8B8 && fmt.data != NULL);
    Color fc = GetImageColor(fmt, 0, 0);
    CHECK(fc.r == 100 && fc.g == 50 && fc.b == 25);
    ImageFormat(&fmt, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
    CHECK(fmt.format == PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
    ImageFormat(&fmt, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    CHECK(fmt.format == PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageFormat(&fmt, PIXELFORMAT_UNCOMPRESSED_R32);
    CHECK(fmt.format == PIXELFORMAT_UNCOMPRESSED_R8G8B8A8); /* rejected */
    UnloadImage(fmt);

    /* Bounds-aware operations */
    Image c = GenImageColor(4, 4, (Color){ 0, 0, 0, 255 });
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 4; x++) {
            unsigned char *p = (unsigned char *)c.data + ((size_t)y * 4 + (size_t)x) * 4;
            p[0] = (unsigned char)(x * 40);
            p[1] = (unsigned char)(y * 40);
            p[2] = 0;
            p[3] = 255;
        }
    ImageCrop(&c, (Rectangle){ -1, -1, 3, 3 });
    CHECK(c.width == 2 && c.height == 2);
    CHECK(GetImageColor(c, 0, 0).r == 0 && GetImageColor(c, 1, 0).r == 40);
    UnloadImage(c);

    Image nn = ImageCopy(rgba);
    ImageResizeNN(&nn, 4, 2);
    CHECK(nn.width == 4 && nn.height == 2);
    CHECK(GetImageColor(nn, 1, 0).g == 50);
    CHECK(GetImageColor(nn, 3, 1).r == 1);
    UnloadImage(nn);

    Image bl = GenImageColor(2, 1, (Color){ 0, 0, 0, 255 });
    SetPixelColor(bl.data, (Color){ 0, 0, 0, 255 }, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    SetPixelColor((unsigned char *)bl.data + 4, (Color){ 100, 100, 100, 255 },
                  PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageResize(&bl, 3, 1);
    Color mid = GetImageColor(bl, 1, 0);
    CHECK(mid.r > 30 && mid.r < 70); /* (0.5/3*2-0.5)=~0.16 -> between 0 and 100 */
    UnloadImage(bl);

    Image cv = GenImageColor(2, 2, (Color){ 1, 2, 3, 255 });
    ImageResizeCanvas(&cv, 4, 4, 1, 1, (Color){ 9, 9, 9, 255 });
    CHECK(cv.width == 4 && GetImageColor(cv, 0, 0).r == 9);
    CHECK(GetImageColor(cv, 1, 1).r == 1);
    CHECK(GetImageColor(cv, 3, 3).r == 9);
    UnloadImage(cv);

    Image pot = GenImageColor(3, 5, RED);
    ImageToPOT(&pot, BLANK);
    CHECK(pot.width == 4 && pot.height == 8);
    UnloadImage(pot);

    Image fl = GenImageColor(2, 2, BLACK);
    SetPixelColor(fl.data, RED, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    SetPixelColor((unsigned char *)fl.data + 4, GREEN, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageFlipHorizontal(&fl);
    CHECK(GetImageColor(fl, 0, 0).g == GREEN.g && GetImageColor(fl, 1, 0).r == RED.r);
    ImageFlipVertical(&fl);
    CHECK(GetImageColor(fl, 1, 1).r == RED.r);
    UnloadImage(fl);

    Image rot = GenImageColor(2, 1, BLACK);
    SetPixelColor(rot.data, RED, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    SetPixelColor((unsigned char *)rot.data + 4, BLUE, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageRotateCW(&rot);
    CHECK(rot.width == 1 && rot.height == 2);
    CHECK(GetImageColor(rot, 0, 0).r == RED.r && GetImageColor(rot, 0, 1).b == BLUE.b);
    ImageRotateCCW(&rot);
    CHECK(rot.width == 2 && rot.height == 1 && GetImageColor(rot, 0, 0).r == RED.r);
    ImageRotate(&rot, 90);
    CHECK(rot.width == 1 && rot.height == 2);
    ImageRotate(&rot, 45); /* ignored */
    CHECK(rot.width == 1 && rot.height == 2);
    UnloadImage(rot);

    /* Colour operations on one pixel */
    Image px = GenImageColor(1, 1, (Color){ 200, 100, 50, 255 });
    ImageColorTint(&px, (Color){ 128, 255, 0, 255 });
    Color pc = GetImageColor(px, 0, 0);
    CHECK(pc.r == 100 && pc.g == 100 && pc.b == 0 && pc.a == 255);
    ImageColorInvert(&px);
    pc = GetImageColor(px, 0, 0);
    CHECK(pc.r == 155 && pc.g == 155 && pc.b == 255);
    ImageColorBrightness(&px, -50);
    CHECK(GetImageColor(px, 0, 0).r == 105);
    ImageColorContrast(&px, 0);
    CHECK(GetImageColor(px, 0, 0).r == 105);
    ImageColorReplace(&px, (Color){ 105, 105, 205, 255 }, GREEN);
    CHECK(GetImageColor(px, 0, 0).g == GREEN.g && GetImageColor(px, 0, 0).r == 0);
    ImageColorGrayscale(&px);
    CHECK(px.format == PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
    UnloadImage(px);

    Image a = GenImageColor(3, 3, (Color){ 0, 0, 0, 0 });
    SetPixelColor((unsigned char *)a.data + 4 * 4, (Color){ 255, 0, 0, 255 }, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    Rectangle border = GetImageAlphaBorder(a, 0.1f);
    CHECK(border.x == 1 && border.y == 1 && border.width == 1 && border.height == 1);
    ImageAlphaClear(&a, (Color){ 0, 0, 0, 0 }, 0.5f);
    CHECK(GetImageColor(a, 0, 0).a == 0);
    CHECK(GetImageColor(a, 1, 1).a == 255);
    ImageAlphaCrop(&a, 0.1f);
    CHECK(a.width == 1 && a.height == 1);
    UnloadImage(a);

    Image am = GenImageColor(2, 1, (Color){ 255, 255, 255, 255 });
    Image mask = GenImageColor(2, 1, (Color){ 0, 0, 0, 255 });
    SetPixelColor((unsigned char *)mask.data + 4, (Color){ 255, 255, 255, 255 }, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageAlphaMask(&am, mask);
    CHECK(GetImageColor(am, 0, 0).a == 0 && GetImageColor(am, 1, 0).a == 255);
    UnloadImage(mask);
    UnloadImage(am);

    Image pm = GenImageColor(1, 1, (Color){ 200, 100, 50, 128 });
    ImageAlphaPremultiply(&pm);
    CHECK(GetImageColor(pm, 0, 0).r == (unsigned char)(200.0f * 128.0f / 255.0f));
    UnloadImage(pm);

    Image clr = GenImageColor(2, 2, BLACK);
    ImageClearBackground(&clr, BLUE);
    CHECK(GetImageColor(clr, 1, 1).b == 241);
    UnloadImage(clr);

    Color *pixels = LoadImageColors(rgba);
    CHECK(pixels && pixels[0].r == 100 && pixels[1].a == 200);
    UnloadImageColors(pixels);

    Image pal = GenImageColor(3, 1, RED);
    SetPixelColor((unsigned char *)pal.data + 4, BLUE, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    SetPixelColor((unsigned char *)pal.data + 8, RED, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    int pcount = 0;
    Color *palette = LoadImagePalette(pal, 8, &pcount);
    CHECK(palette != NULL && pcount == 2);
    UnloadImagePalette(palette);
    UnloadImage(pal);

    CHECK(GetImageColor(rgba, 99, 0).r == 0);
    UnloadImage(img);
    UnloadImage(copy);
    ImageMipmaps(&rgba);
    UnloadImage(rgba);
}

static void test_generators_and_export(void)
{
    Image g = GenImageColor(3, 2, GREEN);
    CHECK(IsImageValid(g) && g.width == 3 && GetImageColor(g, 2, 1).g == 228);
    UnloadImage(g);

    Image chk = GenImageChecked(4, 4, 2, 2, RED, BLUE);
    CHECK(GetImageColor(chk, 0, 0).r == 230 && GetImageColor(chk, 2, 0).b == 241);
    UnloadImage(chk);

    Image gl = GenImageGradientLinear(2, 2, 0, BLACK, WHITE);
    CHECK(GetImageColor(gl, 0, 0).r < 50 && GetImageColor(gl, 0, 1).r > 200);
    UnloadImage(gl);

    Image gr = GenImageGradientRadial(4, 4, 0.0f, WHITE, BLACK);
    CHECK(GetImageColor(gr, 2, 2).r > 200 && GetImageColor(gr, 0, 0).r < 60);
    UnloadImage(gr);

    Image gs = GenImageGradientSquare(4, 4, 0.0f, WHITE, BLACK);
    CHECK(GetImageColor(gs, 2, 2).r > 200);
    UnloadImage(gs);

    SetRandomSeed(42);
    Image wn = GenImageWhiteNoise(8, 8, 0.5f);
    CHECK(IsImageValid(wn) && wn.width == 8);
    UnloadImage(wn);

    Image pn = GenImagePerlinNoise(8, 8, 0, 0, 4.0f);
    CHECK(IsImageValid(pn) && pn.width == 8 && GetImageColor(pn, 0, 0).a == 255);
    UnloadImage(pn);

    SetRandomSeed(7);
    Image cel = GenImageCellular(16, 16, 4);
    CHECK(IsImageValid(cel) && cel.width == 16);
    UnloadImage(cel);

    Image exp = GenImageColor(2, 2, (Color){ 10, 20, 30, 255 });
    int size = 0;
    unsigned char *png = ExportImageToMemory(exp, ".png", &size);
    CHECK(png != NULL && size > 8);
    CHECK(png[0] == 0x89 && png[1] == 'P' && png[2] == 'N' && png[3] == 'G');
    Image back = LoadImageFromMemory(".png", png, size);
    CHECK(IsImageValid(back) && back.width == 2 && GetImageColor(back, 1, 1).r == 10);
    UnloadImage(back);
    MemFree(png);
    CHECK(ExportImageToMemory(exp, ".jpg", &size) == NULL && size == 0);

    s_saved_size = 0;
    CHECK(ExportImage(exp, "out.png"));
    CHECK(s_saved_size > 8 && s_saved[0] == 0x89);
    UnloadImage(exp);
}

static void test_image_draw(void)
{
    Image dst = GenImageColor(16, 16, BLACK);

    ImageDrawPixel(&dst, 1, 1, RED);
    CHECK(GetImageColor(dst, 1, 1).r == 230);
    ImageDrawPixel(&dst, -1, 0, RED);
    ImageDrawPixel(&dst, 99, 0, RED);

    ImageDrawLine(&dst, 0, 0, 5, 0, GREEN);
    CHECK(GetImageColor(dst, 3, 0).g == 228);
    ImageDrawLineV(&dst, (Vector2){ 0, 2 }, (Vector2){ 0, 5 }, BLUE);
    CHECK(GetImageColor(dst, 0, 4).b == 241);
    ImageDrawLineEx(&dst, (Vector2){ 2, 8 }, (Vector2){ 12, 8 }, 3, WHITE);
    CHECK(GetImageColor(dst, 7, 8).r == 255 && GetImageColor(dst, 7, 9).r == 255);
    Vector2 lp[3] = { { 0, 12 }, { 4, 12 }, { 4, 15 } };
    ImageDrawLineStrip(&dst, lp, 3, RED);
    CHECK(GetImageColor(dst, 2, 12).r == 230 && GetImageColor(dst, 4, 14).r == 230);

    ImageDrawRectangle(&dst, 10, 10, 3, 3, YELLOW);
    CHECK(GetImageColor(dst, 11, 11).r == 253);
    ImageDrawRectangleV(&dst, (Vector2){ 1, 13 }, (Vector2){ 2, 1 }, MAGENTA);
    CHECK(GetImageColor(dst, 2, 13).r == 255 && GetImageColor(dst, 2, 13).b == 255);
    ImageDrawRectangleRec(&dst, (Rectangle){ 6, 12, 2, 2 }, PINK);
    CHECK(GetImageColor(dst, 7, 13).g == 109);
    ImageDrawRectangleLines(&dst, 12, 12, 4, 4, GREEN);
    CHECK(GetImageColor(dst, 12, 12).g == 228 && GetImageColor(dst, 13, 13).g == 0);
    ImageDrawRectangleLinesEx(&dst, (Rectangle){ 0, 0, 6, 6 }, 2, WHITE);
    CHECK(GetImageColor(dst, 0, 0).r == 255 && GetImageColor(dst, 3, 3).r == 0);

    Image gr = GenImageColor(4, 4, BLACK);
    ImageDrawRectangleGradientEx(&gr, (Rectangle){ 0, 0, 4, 4 }, RED, GREEN, BLUE, WHITE);
    CHECK(GetImageColor(gr, 0, 0).r == 230);
    CHECK(GetImageColor(gr, 3, 3).b == 241);
    UnloadImage(gr);

    Image rot = GenImageColor(16, 16, BLACK);
    ImageDrawRectanglePro(&rot, (Rectangle){ 8, 8, 8, 8 }, (Vector2){ 4, 4 }, 45.0f, RED);
    CHECK(GetImageColor(rot, 8, 8).r == RED.r);
    UnloadImage(rot);

    Image circ = GenImageColor(16, 16, BLACK);
    ImageDrawCircle(&circ, 8, 8, 4, RED);
    CHECK(GetImageColor(circ, 8, 8).r == 230 && GetImageColor(circ, 0, 0).r == 0);
    ImageDrawCircleV(&circ, (Vector2){ 8, 8 }, 2, BLUE);
    CHECK(GetImageColor(circ, 8, 8).b == 241);
    ImageDrawCircleLines(&circ, 8, 8, 6, GREEN);
    CHECK(GetImageColor(circ, 14, 8).g == 228);
    ImageDrawCircleLinesV(&circ, (Vector2){ 8, 8 }, 3, WHITE);
    CHECK(GetImageColor(circ, 11, 8).r == 255);
    ImageDrawCircleGradient(&circ, (Vector2){ 8, 8 }, 2.0f, WHITE, BLACK);
    CHECK(GetImageColor(circ, 8, 8).r > 200);
    UnloadImage(circ);

    Image tri = GenImageColor(16, 16, BLACK);
    ImageDrawTriangle(&tri, (Vector2){ 1, 1 }, (Vector2){ 14, 1 }, (Vector2){ 1, 14 }, RED);
    CHECK(GetImageColor(tri, 3, 3).r == 230 && GetImageColor(tri, 12, 12).r == 0);
    ImageDrawTriangleLines(&tri, (Vector2){ 1, 1 }, (Vector2){ 14, 1 }, (Vector2){ 1, 14 }, WHITE);
    CHECK(GetImageColor(tri, 5, 1).r == 255);
    Vector2 fan[4] = { { 8, 8 }, { 9, 6 }, { 11, 8 }, { 9, 10 } };
    ImageDrawTriangleFan(&tri, fan, 4, BLUE);
    CHECK(GetImageColor(tri, 9, 8).b == 241);
    Vector2 strip[4] = { { 2, 8 }, { 6, 8 }, { 2, 12 }, { 6, 12 } };
    ImageDrawTriangleStrip(&tri, strip, 4, GREEN);
    CHECK(GetImageColor(tri, 3, 9).g == 228);
    ImageDrawTriangleGradient(&tri, (Vector2){ 10, 1 }, (Vector2){ 14, 1 }, (Vector2){ 10, 5 }, RED,
                              GREEN, BLUE);
    Color gc = GetImageColor(tri, 11, 2);
    CHECK(gc.r > 0 || gc.g > 0 || gc.b > 0);
    UnloadImage(tri);

    Image src = GenImageColor(2, 2, (Color){ 200, 100, 50, 255 });
    Image back = GenImageColor(8, 8, BLACK);
    ImageDrawImage(&back, src, 1, 1, WHITE);
    CHECK(GetImageColor(back, 1, 1).r == 200 && GetImageColor(back, 2, 2).g == 100);
    ImageDrawImage(&back, src, 4, 4, (Color){ 128, 128, 128, 255 });
    CHECK(GetImageColor(back, 4, 4).r == 100);
    ImageDrawImageRec(&back, src, (Rectangle){ 0, 0, 1, 1 }, (Vector2){ 6, 1 }, WHITE);
    CHECK(GetImageColor(back, 6, 1).r == 200);
    ImageDrawImageEx(&back, src, (Vector2){ 0, 4 }, 0.0f, 2.0f, WHITE);
    CHECK(GetImageColor(back, 3, 7).r == 200);
    ImageDrawImagePro(&back, src, (Rectangle){ 0, 0, 2, 2 }, (Rectangle){ 4, 4, 2, 2 },
                      (Vector2){ 1, 1 }, 0.0f, WHITE);
    CHECK(GetImageColor(back, 4, 4).r == 200);
    UnloadImage(back);
    UnloadImage(src);
    UnloadImage(dst);
}

int main(void)
{
    test_pixels();
    test_image_ops();
    test_generators_and_export();
    test_image_draw();
    if (s_failures) {
        fprintf(stderr, "test_image_ops: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_image_ops: ok\n");
    return 0;
}
