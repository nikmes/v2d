#include <raylib.h>
#include <v2d.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/kernel/processmgr.h>

unsigned int _newlib_heap_size_user = 64u * 1024u * 1024u;
const unsigned int sceUserMainThreadStackSize = 1u * 1024u * 1024u;

static int g_pass;
static int g_fail;

static void check(const char *name, int ok)
{
    if (ok) {
        g_pass++;
        TraceLog(LOG_INFO, "2DGAPS PASS %s", name);
    } else {
        g_fail++;
        TraceLog(LOG_ERROR, "2DGAPS FAIL %s", name);
    }
}

static int color_near(Color a, Color b, int tol)
{
    return abs((int)a.r - (int)b.r) <= tol && abs((int)a.g - (int)b.g) <= tol &&
           abs((int)a.b - (int)b.b) <= tol;
}

int main(void)
{
    InitWindow(960, 544, "v2d raylib_2d_gaps");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    const char *dir = v2d_user_dir();
    char path[256];

    /* ---- T0: shapes texture ---- */
    Texture2D white = GetShapesTexture();
    Rectangle srec = GetShapesTextureRectangle();
    check("shapes_default",
          white.id != 0 && white.width == 1 && white.height == 1 && srec.x == 0 &&
              srec.y == 0 && srec.width == 1 && srec.height == 1);

    Image checker = GenImageColor(2, 2, BLANK);
    SetPixelColor((unsigned char *)checker.data + 0, RED, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    SetPixelColor((unsigned char *)checker.data + 4, GREEN, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    SetPixelColor((unsigned char *)checker.data + 8, BLUE, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    SetPixelColor((unsigned char *)checker.data + 12, WHITE, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    Texture2D shape_tex = LoadTextureFromImage(checker);
    SetTextureFilter(shape_tex, TEXTURE_FILTER_POINT);
    UnloadImage(checker);
    SetShapesTexture(shape_tex, (Rectangle){ 0, 0, 2, 2 });
    check("shapes_custom", GetShapesTexture().id == shape_tex.id &&
                               GetShapesTextureRectangle().width == 2.0f);

    /* ---- T3: raw / animated image loading ---- */
    unsigned char rawbuf[2 + 4 * 2 * 4];
    rawbuf[0] = 0xAA;
    rawbuf[1] = 0xBB;
    for (int i = 0; i < 32; i++) rawbuf[2 + i] = (unsigned char)(i * 7 + 1);
    snprintf(path, sizeof(path), "%s/raw.bin", dir);
    check("raw_save", SaveFileData(path, rawbuf, (int)sizeof(rawbuf)));
    Image raw = LoadImageRaw(path, 4, 2, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 2);
    check("image_raw", raw.data != NULL && raw.width == 4 && raw.height == 2 &&
                           ((unsigned char *)raw.data)[31] == rawbuf[2 + 31]);
    UnloadImage(raw);
    check("image_raw_bad", LoadImageRaw(path, 4, 2, PIXELFORMAT_UNCOMPRESSED_R32, 2).data == NULL);

    int frames = 0;
    Image gif = LoadImageAnim("2d_gaps/anim3.gif", &frames);
    check("image_anim_gif", frames == 3 && gif.data != NULL && gif.width == 8 && gif.height == 8);
    if (gif.data) UnloadImage(gif);
    frames = 0;
    int gif_size = 0;
    unsigned char *gif_bytes = LoadFileData("2d_gaps/anim3.gif", &gif_size);
    Image gif2 = LoadImageAnimFromMemory(".gif", gif_bytes, gif_size, &frames);
    check("image_anim_mem", frames == 3 && gif2.data != NULL && gif2.width == 8);
    if (gif2.data) UnloadImage(gif2);
    if (gif_bytes) UnloadFileData(gif_bytes);

    /* ---- T1/T2: font data, atlas, image text, XNA font ---- */
    int ttf_size = 0;
    unsigned char *ttf = LoadFileData("2d_gaps/font.ttf", &ttf_size);
    int glyph_count = 0;
    GlyphInfo *glyphs = LoadFontData(ttf, ttf_size, 16, NULL, 0, FONT_DEFAULT, &glyph_count);
    check("font_data", glyphs != NULL && glyph_count > 0 && glyphs[0].image.data != NULL);
    Rectangle *recs = NULL;
    Image atlas = GenImageFontAtlas(glyphs, &recs, glyph_count, 16, 4, 0);
    check("font_atlas0", atlas.data != NULL && recs != NULL &&
                             atlas.format == PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA);
    if (atlas.data) UnloadImage(atlas);
    free(recs);
    recs = NULL;
    Image atlas1 = GenImageFontAtlas(glyphs, &recs, glyph_count, 16, 4, 1);
    check("font_atlas1", atlas1.data != NULL && recs != NULL);
    if (atlas1.data) UnloadImage(atlas1);
    free(recs);
    if (glyphs) UnloadFontData(glyphs, glyph_count);

    Image txt = ImageText("2D GAPS", 32, WHITE);
    check("image_text", txt.data != NULL && txt.format == PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 &&
                            txt.width > 0 && txt.height == 32);
    Image txt_big = ImageTextEx(GetFontDefault(), "Hi", 64, 2, YELLOW);
    check("image_text_ex", txt_big.data != NULL && txt_big.height == 64);
    Image gt = GenImageText(4, 2, "ABC");
    check("gen_image_text", gt.data != NULL && ((unsigned char *)gt.data)[2] == 'C' &&
                                gt.format == PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
    UnloadImage(gt);
    Image canvas = GenImageColor(240, 96, BLANK);
    ImageDrawText(&canvas, "A", 4, 0, 32, SKYBLUE);
    ImageDrawTextEx(&canvas, GetFontDefault(), "BC", (Vector2){ 40, 0 }, 32, 1, WHITE);
    ImageDrawTextPro(&canvas, GetFontDefault(), "D", (Vector2){ 180, 50 }, (Vector2){ 0, 0 }, 30,
                     32, 1, PINK);
    int drawn = 0;
    for (int i = 0; i < canvas.width * canvas.height; i++) {
        if (((unsigned char *)canvas.data)[i * 4 + 3] > 0) drawn++;
    }
    check("image_draw_text", drawn > 20);

    Image xna = GenImageColor(32, 16, MAGENTA);
    ImageDrawRectangle(&xna, 4, 4, 8, 8, WHITE);
    ImageDrawRectangle(&xna, 16, 4, 8, 8, WHITE);
    Font xna_font = LoadFontFromImage(xna, MAGENTA, 'A');
    check("font_from_image", IsFontValid(xna_font) && xna_font.glyphCount == 2);
    UnloadImage(xna);
    snprintf(path, sizeof(path), "%s/font_code.h", dir);
    check("export_font_code", ExportFontAsCode(xna_font, path));

    /* ---- T4: filters and image export code ---- */
    Image fimg = GenImageColor(5, 5, (Color){ 0, 0, 0, 255 });
    SetPixelColor((unsigned char *)fimg.data + (2 * 5 + 2) * 4, WHITE,
                  PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageBlurGaussian(&fimg, 1);
    Color bc = GetImageColor(fimg, 2, 2);
    Color nb = GetImageColor(fimg, 2, 1);
    check("image_blur", bc.r > 0 && bc.r < 255 && nb.r > 0);
    UnloadImage(fimg);
    Image kimg = GenImageColor(3, 3, BLACK);
    SetPixelColor((unsigned char *)kimg.data + 4 * 4, WHITE, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const float box[9] = { 1.0f / 9, 1.0f / 9, 1.0f / 9, 1.0f / 9, 1.0f / 9, 1.0f / 9,
                           1.0f / 9, 1.0f / 9, 1.0f / 9 };
    ImageKernelConvolution(&kimg, box, 9);
    Color kc = GetImageColor(kimg, 1, 1);
    check("image_kernel", kc.r > 20 && kc.r < 40 && kc.a == 255);
    UnloadImage(kimg);
    Image dimg = GenImageColor(2, 2, (Color){ 100, 150, 200, 255 });
    ImageDither(&dimg, 5, 6, 5, 0);
    Color dc = GetImageColor(dimg, 0, 0);
    check("image_dither", dimg.format == PIXELFORMAT_UNCOMPRESSED_R5G6B5 && dc.r == 98 &&
                              dc.g == 149 && dc.b == 205);
    snprintf(path, sizeof(path), "%s/image_code.h", dir);
    check("export_image_code", ExportImageAsCode(dimg, path));
    UnloadImage(dimg);

    /* ---- T3: cubemap loading ---- */
    Image strip = GenImageColor(96, 16, BLACK);
    static const Color fcols[6] = { {255,0,0,255}, {0,255,0,255}, {0,0,255,255},
                                    {255,255,0,255}, {255,0,255,255}, {0,255,255,255} };
    for (int f = 0; f < 6; f++) ImageDrawRectangle(&strip, f * 16, 0, 16, 16, fcols[f]);
    TextureCubemap cube = LoadTextureCubemap(strip, CUBEMAP_LAYOUT_AUTO_DETECT);
    UnloadImage(strip);
    check("texture_cubemap", cube.id != 0 && cube.width == 16 && cube.height == 16 &&
                                 IsTextureValid(cube));
    V2dTextureStats ts_after;
    UnloadTexture(cube);
    v2d_texture_get_stats(&ts_after);
    check("cubemap_unload", !IsTextureValid(cube));

    Texture2D img_tex = LoadTextureFromImage(txt);
    Texture2D canvas_tex = LoadTextureFromImage(canvas);
    UnloadImage(canvas);

    /* ---- visual demo + readback probe ---- */
    Image probe = { 0 };
    for (int frame = 0; frame < 100 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground((Color){ 16, 16, 24, 255 });
        SetShapesTexture(shape_tex, (Rectangle){ 0, 0, 2, 2 });
        DrawRectangle(100, 100, 64, 64, WHITE);
        DrawCircle(210, 132, 24, WHITE);
        DrawRectangleGradientH(300, 100, 160, 64, RED, BLUE);
        DrawTriangle((Vector2){ 540, 100 }, (Vector2){ 500, 164 }, (Vector2){ 580, 164 }, WHITE);
        DrawLineEx((Vector2){ 480, 40 }, (Vector2){ 600, 90 }, 6.0f, WHITE);
        SetShapesTexture((Texture2D){ 0 }, (Rectangle){ 0, 0, 0, 0 });
        DrawTexture(img_tex, 20, 220, WHITE);
        DrawTexture(canvas_tex, 20, 260, WHITE);
        if (IsFontValid(xna_font)) DrawTextEx(xna_font, "AB", (Vector2){ 300, 240 }, 32, 2, WHITE);
        DrawRectangle(640, 100, 60, 40, DARKGREEN);
        EndDrawing();
        if (frame == 5) {
            probe = LoadImageFromScreen();
            check("readback_size", probe.data != NULL && probe.width == 960 && probe.height == 544);
            if (probe.data) {
                Color p1 = GetImageColor(probe, 102, 102);
                Color p2 = GetImageColor(probe, 140, 102);
                Color p3 = GetImageColor(probe, 102, 140);
                check("probe_shapes_checker", color_near(p1, RED, 40) && color_near(p2, GREEN, 40) &&
                                                 color_near(p3, BLUE, 40));
                Color bgp = GetImageColor(probe, 900, 500);
                check("probe_bg", bgp.r < 40 && bgp.g < 40 && bgp.b < 50);
                UnloadImage(probe);
            }
        }
        if (frame == 60) {
            TakeScreenshot("2d_gaps.png");
            TraceLog(LOG_INFO, "2DGAPS screenshot requested");
        }
    }
    TraceLog(LOG_INFO, "2DGAPS SUMMARY pass=%d fail=%d", g_pass, g_fail);
    v2d_texture_get_stats(&ts_after);
    TraceLog(LOG_INFO, "2DGAPS textures live=%u bytes=%u", ts_after.live, ts_after.bytes);
    UnloadTexture(canvas_tex);
    UnloadTexture(img_tex);
    UnloadImage(txt);
    UnloadImage(txt_big);
    UnloadTexture(shape_tex);
    if (IsFontValid(xna_font)) UnloadFont(xna_font);
    if (ttf) UnloadFileData(ttf);
    v2d_request_close();
    CloseWindow();
    return g_fail ? 1 : 0;
}
