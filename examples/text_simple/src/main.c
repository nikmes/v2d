/* S06 example: default embedded font, block probes, DrawText/DrawFPS. */
#include <raylib.h>
#include <v2d.h>

#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d text simple");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    const Color bg = { 20, 20, 30, 255 };
    /* U+2588 blocks centred on probes (positions computed from the host font reference). */
    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(bg);

        DrawText("v2d native SceGxm text", 20, 20, 24, RAYWHITE);
        DrawText("The quick brown fox jumps over the lazy dog", 20, 120, 20, GRAY);
        DrawTextEx(GetFontDefault(), "DrawTextEx size 32", (Vector2){ 20, 160 }, 32.0f, 3.0f,
                   SKYBLUE);

        DrawTextCodepoint(GetFontDefault(), 0x2588, (Vector2){ 61.6f, 48.8f }, 128.0f,
                          (Color){ 255, 0, 0, 255 }); /* probe_100_100 */
        DrawTextCodepoint(GetFontDefault(), 0x2588, (Vector2){ 201.6f, 368.8f }, 128.0f,
                          (Color){ 255, 255, 255, 128 }); /* probe_240_420 */
        DrawTextCodepoint(GetFontDefault(), 0x2588, (Vector2){ 441.6f, 220.8f }, 128.0f,
                          (Color){ 0, 255, 0, 255 }); /* center */

        DrawFPS(10, 508);
        EndDrawing();
    }

    v2d_request_close();
    CloseWindow();
    return 0;
}
