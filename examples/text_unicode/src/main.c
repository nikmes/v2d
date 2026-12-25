/* S06 example: UTF-8 Latin-1 + symbols, MeasureTextEx, newlines + SetTextLineSpacing. */
#include <raylib.h>
#include <v2d.h>

#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d text unicode");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    const char *latin = "caf\xC3\xA9 na\xC3\xAFve r\xC3\xA9sum\xC3\xA9 \xE2\x80\x94 \xC2\xA1Hola! \xC2\xBFQu\xC3\xA9 tal?";
    const char *symbols = "\xC2\xA9 \xC2\xB0 \xC2\xB1 \xC2\xBD \xC3\x97 \xC3\xB7 \xE2\x86\x92 \xE2\x99\xA5 \xE2\x96\x88 \xE2\x98\x85 \xE2\x9C\x93";
    const char *multi = "line one\nline two\nline three";

    Vector2 ms = MeasureTextEx(GetFontDefault(), symbols, 32.0f, 3.0f);
    Vector2 ml = MeasureTextEx(GetFontDefault(), latin, 24.0f, 2.0f);
    SetTextLineSpacing(6);
    Vector2 mm = MeasureTextEx(GetFontDefault(), multi, 20.0f, 2.0f);
    TraceLog(LOG_INFO, "unicode: symbols=%.1fx%.1f latin=%.1fx%.1f multiline=%.1fx%.1f (spacing 6, expect h=72)",
             ms.x, ms.y, ml.x, ml.y, mm.x, mm.y);
    bool ok = (mm.y == 72.0f);
    TraceLog(LOG_INFO, "unicode: measure check %s", ok ? "ok" : "FAIL");

    const Color bg = { 20, 20, 30, 255 };
    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(bg);

        DrawTextEx(GetFontDefault(), latin, (Vector2){ 20, 20 }, 24.0f, 2.0f, RAYWHITE);
        DrawTextEx(GetFontDefault(), symbols, (Vector2){ 20, 130 }, 32.0f, 3.0f, RAYWHITE);
        DrawRectangleLines(16, 126, (int)ms.x + 8, (int)ms.y + 8, DARKGRAY);
        DrawTextEx(GetFontDefault(), multi, (Vector2){ 20, 240 }, 20.0f, 2.0f, GRAY);

        /* U+2588 blocks centred on probes (host-computed positions). */
        DrawTextCodepoint(GetFontDefault(), 0x2588, (Vector2){ 441.6f, 220.8f }, 128.0f,
                          (Color){ 0, 255, 0, 255 }); /* center */
        DrawTextCodepoint(GetFontDefault(), 0x2588, (Vector2){ 201.6f, 368.8f }, 128.0f,
                          (Color){ 255, 128, 0, 255 }); /* probe_240_420 */

        DrawFPS(10, 508);
        EndDrawing();
    }

    SetTextLineSpacing(2);
    v2d_request_close();
    CloseWindow();
    return 0;
}
