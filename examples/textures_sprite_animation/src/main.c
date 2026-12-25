#include <raylib.h>
#include <v2d.h>

#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d textures sprite animation");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    Texture2D sheet = LoadTexture("app0:assets/sheet160x32.png");
    TraceLog(LOG_INFO, "textures_sprite_animation: sheet valid=%d %dx%d mips=%d",
             IsTextureValid(sheet), sheet.width, sheet.height, sheet.mipmaps);

    const Color bg = { 20, 20, 30, 255 };
    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(bg);
        int anim = (frame / 10) % 4;
        /* Animated frame 2x upscaled around the centre probe (last frame -> yellow). */
        DrawTexturePro(sheet, (Rectangle){ (float)(anim * 32), 0, 32, 32 },
                       (Rectangle){ 440, 232, 80, 80 }, (Vector2){ 0, 0 }, 0.0f, WHITE);
        /* Rotating sprite (exercises origin + rotation, off the probes). */
        DrawTexturePro(sheet, (Rectangle){ (float)(anim * 32), 0, 32, 32 },
                       (Rectangle){ 100, 300, 64, 64 }, (Vector2){ 32, 32 },
                       (float)frame, WHITE);
        /* White frame tinted orange under probe_700_400. */
        DrawTexturePro(sheet, (Rectangle){ 128, 0, 32, 32 }, (Rectangle){ 670, 370, 60, 60 },
                       (Vector2){ 0, 0 }, 0.0f, (Color){ 255, 128, 0, 255 });
        EndDrawing();
    }

    UnloadTexture(sheet);
    TraceLog(LOG_INFO, "textures_sprite_animation: unloaded (valid=%d)", IsTextureValid(sheet));
    v2d_request_close();
    CloseWindow();
    return 0;
}
