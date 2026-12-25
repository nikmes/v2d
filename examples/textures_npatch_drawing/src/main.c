#include <raylib.h>
#include <v2d.h>

#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d textures npatch drawing");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    Texture2D panel = LoadTexture("app0:assets/panel96x96.png");
    TraceLog(LOG_INFO, "textures_npatch_drawing: panel valid=%d %dx%d mips=%d",
             IsTextureValid(panel), panel.width, panel.height, panel.mipmaps);

    NPatchInfo info = { 0 };
    info.source = (Rectangle){ 0, 0, 96, 96 };
    info.left = 32;
    info.top = 32;
    info.right = 32;
    info.bottom = 32;
    info.layout = NPATCH_NINE_PATCH;

    const Color bg = { 20, 20, 30, 255 };
    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(bg);
        /* Main 9-slice panel: corners stay 32 px; centre/edges stretch.
         * probe_100_100 = corner red, center = white, probe_700_400 = bottom edge green. */
        DrawTextureNPatch(panel, info, (Rectangle){ 80, 80, 800, 344 },
                          (Vector2){ 0, 0 }, 0.0f, WHITE);
        /* Small rotated panel to exercise origin/rotation (off the probes). */
        DrawTextureNPatch(panel, info, (Rectangle){ 820, 30, 100, 100 },
                          (Vector2){ 50, 50 }, 15.0f, WHITE);
        EndDrawing();
    }

    UnloadTexture(panel);
    TraceLog(LOG_INFO, "textures_npatch_drawing: unloaded (valid=%d)", IsTextureValid(panel));
    v2d_request_close();
    CloseWindow();
    return 0;
}
