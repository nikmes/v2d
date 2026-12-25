/* S06 example: LoadFont / LoadFontEx / LoadFontFromMemory from VPK assets, plus an
 * orientation check (big 'F') and block probes from loaded fonts. */
#include <raylib.h>
#include <v2d.h>

#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d text font loading");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    static int all_cps[197];
    int n = 0;
    for (int c = 0x20; c <= 0x7E; c++) all_cps[n++] = c;
    for (int c = 0xA0; c <= 0xFF; c++) all_cps[n++] = c;
    all_cps[n++] = 0x2588;
    all_cps[n++] = 0x2192;
    all_cps[n++] = 0x2665;
    all_cps[n++] = 0x2022;
    all_cps[n++] = 0x2605;
    all_cps[n++] = 0x2713;

    const char *path = "app0:assets/DejaVuSans-subset.ttf";
    Font f64 = LoadFontEx(path, 64, all_cps, n);
    const int f_cp = 'F';
    Font fF = LoadFontEx(path, 128, &f_cp, 1);
    Font f32 = LoadFont(path);
    TraceLog(LOG_INFO, "font_loading: f64 valid=%d base=%d glyphs=%d; fF valid=%d base=%d glyphs=%d; f32 valid=%d base=%d glyphs=%d",
             IsFontValid(f64), f64.baseSize, f64.glyphCount,
             IsFontValid(fF), fF.baseSize, fF.glyphCount,
             IsFontValid(f32), f32.baseSize, f32.glyphCount);

    const Color bg = { 20, 20, 30, 255 };
    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(bg);

        DrawTextEx(f32, "LoadFont default 32px", (Vector2){ 20, 20 }, 32.0f, 4.0f, RAYWHITE);
        DrawTextEx(f64, "Loaded TTF!", (Vector2){ 160, 140 }, 40.0f, 4.0f, WHITE);

        DrawTextCodepoint(f64, 0x2588, (Vector2){ 79.0f, 68.0f }, 64.0f,
                          (Color){ 255, 255, 255, 128 }); /* probe_100_100 */
        DrawTextCodepoint(f64, 0x2588, (Vector2){ 459.0f, 240.0f }, 64.0f,
                          (Color){ 255, 0, 0, 255 }); /* center */
        /* 'F' drawn with a font whose only glyph is F at baseSize 128: the lower probe
         * hits the solid stem (red); a vertical flip would leave it background. */
        DrawTextCodepoint(fF, 'F', (Vector2){ 660.0f, 200.0f }, 256.0f,
                          (Color){ 255, 0, 0, 255 }); /* probe_700_400 */

        DrawFPS(10, 508);
        EndDrawing();
    }

    UnloadFont(f64);
    UnloadFont(fF);
    UnloadFont(f32);
    TraceLog(LOG_INFO, "font_loading: unloaded (f64 valid=%d fF valid=%d f32 valid=%d)",
             IsFontValid(f64), IsFontValid(fF), IsFontValid(f32));
    v2d_request_close();
    CloseWindow();
    return 0;
}
