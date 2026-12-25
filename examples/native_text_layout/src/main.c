/* S10 native example: text layout, rotated text, codepoint drawing and string helpers. */
#include <raylib.h>
#include <v2d.h>
#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d native text layout");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    const char *text = "raylib is a simple and easy-to-use library to enjoy videogames programming";
    int wordCount = 0;
    char **words = TextSplit(text, ' ', &wordCount);
    TraceLog(LOG_INFO, "native_text_layout: words=%d first='%s' last='%s' upper='%s'", wordCount,
             words[0], words[wordCount - 1], TextToUpper("v2d layout"));
    int cps[3] = { 'v', '2', 'd' };
    Vector2 cpSize = MeasureTextCodepoints(GetFontDefault(), cps, 3, 32.0f, 2.0f);
    Vector2 m = MeasureTextEx(GetFontDefault(), "v2d", 32.0f, 2.0f);
    TraceLog(LOG_INFO, "native_text_layout: measure text=%.1fx%.1f codepoints=%.1fx%.1f len=%u",
             m.x, m.y, cpSize.x, cpSize.y, TextLength("v2d"));

    for (int frame = 0; frame < 300 && !WindowShouldClose(); frame++) {
        if (frame % 60 == 0) {
            V2dStats st;
            v2d_stats(&st);
            TraceLog(LOG_INFO,
                     "native_text_layout: frame=%d fps=%d draws=%u vertices=%u text=%u/%u/%u",
                     frame, GetFPS(), st.draws, st.vertices, st.text_fonts, st.text_glyphs,
                     st.text_pages);
        }
        BeginDrawing();
        ClearBackground((Color){ 18, 20, 30, 255 });
        DrawRectangle(450, 250, 60, 44, (Color){ 0, 128, 255, 255 });
        DrawText("v2d native text layout", 30, 24, 28, RAYWHITE);
        /* Word-wrapped paragraph built from TextSplit + MeasureTextEx */
        float x = 30.0f;
        float y = 80.0f;
        for (int i = 0; i < wordCount; i++) {
            Vector2 w = MeasureTextEx(GetFontDefault(), words[i], 24.0f, 2.0f);
            if (x + w.x > 900.0f) {
                x = 30.0f;
                y += 30.0f;
            }
            DrawTextEx(GetFontDefault(), words[i], (Vector2){ x, y }, 24.0f, 2.0f, SKYBLUE);
            x += w.x + 8.0f;
        }
        /* Rotated text around an origin */
        DrawTextPro(GetFontDefault(), "rotated text", (Vector2){ 740.0f, 400.0f },
                    (Vector2){ 0.0f, 0.0f }, -25.0f, 26.0f, 2.0f, YELLOW);
        /* Codepoint array drawing */
        DrawTextCodepoints(GetFontDefault(), cps, 3, (Vector2){ 100.0f, 440.0f }, 48.0f, 3.0f,
                           PINK);
        DrawText(TextFormat("TextToPascal: %s  snake: %s", TextToPascal("hello_world"),
                            TextToSnake("HelloWorld")),
                 30, 500, 18, GRAY);
        DrawFPS(900, 12);
        EndDrawing();
        if (frame == 120) {
            Image shot = LoadImageFromScreen();
            if (shot.data) {
                Color c = GetImageColor(shot, 480, 272);
                Color bg = GetImageColor(shot, 0, 0);
                TraceLog(LOG_INFO,
                         "native_text_layout: readback %dx%d center=(%u,%u,%u,%u) bg=(%u,%u,%u,%u)",
                         shot.width, shot.height, c.r, c.g, c.b, c.a, bg.r, bg.g, bg.b, bg.a);
                UnloadImage(shot);
            } else {
                TraceLog(LOG_WARNING, "native_text_layout: LoadImageFromScreen failed");
            }
            TakeScreenshot("screenshot.png");
        }
    }

    V2dStats st;
    v2d_stats(&st);
    TraceLog(LOG_INFO, "native_text_layout: final draws=%u vertices=%u fonts=%u glyphs=%u pages=%u bytes=%u",
             st.draws, st.vertices, st.text_fonts, st.text_glyphs, st.text_pages, st.text_bytes);
    CloseWindow();
    return 0;
}
