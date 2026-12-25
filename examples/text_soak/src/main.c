/* S06-T5 soak: 60 s of text-heavy frames with default + one loaded font; logs stable
 * font/page/texture counters every 600 frames and after unload. */
#include <raylib.h>
#include <v2d.h>
#include "v2d_font.h"
#include "v2d_gfx_texture.h"

#include <psp2/kernel/processmgr.h>

static void log_stats(int frame)
{
    uint32_t fonts = 0, glyphs = 0, pages = 0, bytes = 0;
    v2d__font_stats(&fonts, &glyphs, &pages, &bytes);
    V2dGfxTextureStats ts;
    v2d__gfx_texture_stats(&ts);
    TraceLog(LOG_INFO, "soak frame %d: text fonts=%u glyphs=%u pages=%u bytes=%u; textures live=%u bytes=%u peak=%u created=%u freed=%u",
             frame, fonts, glyphs, pages, bytes, ts.live, ts.bytes, ts.peak_bytes, ts.created,
             ts.freed);
}

int main(void)
{
    InitWindow(960, 544, "v2d text soak");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    Font loaded = LoadFontEx("app0:assets/DejaVuSans-subset.ttf", 32, NULL, 0);
    TraceLog(LOG_INFO, "soak: loaded font valid=%d base=%d glyphs=%d", IsFontValid(loaded),
             loaded.baseSize, loaded.glyphCount);

    static const char *lines[] = {
        "The quick brown fox jumps over the lazy dog 0123456789",
        "Sphinx of black quartz, judge my vow! @#$%^&*()",
        "Pack my box with five dozen liquor jugs.",
        "How vexingly quick daft zebras jump.",
    };
    const Color colors[] = { WHITE, RAYWHITE, GRAY, SKYBLUE, LIME, GOLD };
    const Color bg = { 16, 18, 28, 255 };

    for (int frame = 0; frame < 3600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(bg);
        for (int i = 0; i < 30; i++) {
            float y = 8.0f + (float)i * 16.5f;
            float size = 14.0f + (float)(i % 4) * 4.0f;
            const char *line = lines[i % 4];
            if ((i & 1) == 0) {
                DrawTextEx(loaded, line, (Vector2){ 16.0f + (float)((frame + i) % 20), y }, size,
                           1.0f + (float)(i % 3), colors[i % 6]);
            } else {
                DrawTextEx(GetFontDefault(), line,
                           (Vector2){ 20.0f + (float)((frame + i) % 30), y }, size,
                           1.0f + (float)(i % 3), colors[(i + 2) % 6]);
            }
        }
        DrawFPS(880, 8);
        EndDrawing();
        if ((frame % 600) == 0) log_stats(frame);
    }

    UnloadFont(loaded);
    log_stats(3600);
    TraceLog(LOG_INFO, "soak: unloaded font valid=%d", IsFontValid(loaded));
    v2d_request_close();
    CloseWindow();
    return 0;
}
