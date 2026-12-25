#include <raylib.h>
#include <v2d.h>

#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d core render texture");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    RenderTexture2D rtA = LoadRenderTexture(320, 180);
    RenderTexture2D rtB = LoadRenderTexture(101, 63);   /* odd width/height */
    RenderTexture2D rtC = LoadRenderTexture(200, 120);
    TraceLog(LOG_INFO,
             "core_render_texture: rtA=%d(%dx%d) rtB=%d(%dx%d) rtC=%d(%dx%d) texA=%d texB=%d texC=%d",
             IsRenderTextureValid(rtA), rtA.texture.width, rtA.texture.height,
             IsRenderTextureValid(rtB), rtB.texture.width, rtB.texture.height,
             IsRenderTextureValid(rtC), rtC.texture.width, rtC.texture.height,
             IsTextureValid(rtA.texture), IsTextureValid(rtB.texture), IsTextureValid(rtC.texture));

    const Color bg = { 20, 20, 30, 255 };
    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(bg);

        /* RT A (320x180): green fill, red top-left, white bottom-right; drawn scaled. */
        BeginTextureMode(rtA);
        ClearBackground((Color){ 0, 228, 48, 255 });
        DrawRectangle(0, 0, 120, 45, (Color){ 255, 0, 0, 255 });
        DrawRectangle(200, 120, 120, 60, (Color){ 255, 255, 255, 255 });
        EndTextureMode();

        /* RT B (101x63, odd size): green fill, white block around (50,32); drawn 1:1. */
        BeginTextureMode(rtB);
        ClearBackground((Color){ 0, 228, 48, 255 });
        DrawRectangle(30, 15, 70, 47, (Color){ 255, 255, 255, 255 });
        EndTextureMode();

        /* RT C (200x120): transparent background; magenta top-left, cyan bottom-left. */
        BeginTextureMode(rtC);
        ClearBackground(BLANK);
        DrawRectangle(0, 0, 100, 60, (Color){ 255, 0, 255, 255 });
        DrawRectangle(0, 60, 100, 60, (Color){ 0, 255, 255, 255 });
        EndTextureMode();

        /* Composite on screen. */
        DrawTexturePro(rtA.texture, (Rectangle){ 0, 0, 320, 180 },
                       (Rectangle){ 80, 80, 800, 344 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
        DrawTexture(rtB.texture, 650, 368, WHITE);        /* 1:1 over RT A; probe 700,400 -> white */
        DrawRectangle(640, 40, 200, 120, WHITE);          /* white behind transparent RT C */
        DrawTexture(rtC.texture, 640, 40, WHITE);         /* probe 760,150 -> transparent -> white */
        EndDrawing();
    }

    UnloadRenderTexture(rtA);
    UnloadRenderTexture(rtB);
    UnloadRenderTexture(rtC);
    TraceLog(LOG_INFO, "core_render_texture: unloaded (rtA=%d rtB=%d rtC=%d texA=%d texB=%d texC=%d)",
             IsRenderTextureValid(rtA), IsRenderTextureValid(rtB), IsRenderTextureValid(rtC),
             IsTextureValid(rtA.texture), IsTextureValid(rtB.texture), IsTextureValid(rtC.texture));
    v2d_request_close();
    CloseWindow();
    return 0;
}
