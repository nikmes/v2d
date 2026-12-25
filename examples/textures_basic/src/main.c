#include <raylib.h>
#include <v2d.h>

#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d textures basic");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    Texture2D quad = LoadTexture("app0:assets/quadrants64.png");
    Texture2D npot = LoadTexture("app0:assets/npot40x24.png");
    Texture2D mipdot = LoadTexture("app0:assets/mipdot64.png");
    TraceLog(LOG_INFO, "textures_basic: quad valid=%d %dx%d mips=%d, npot valid=%d %dx%d mips=%d, mipdot valid=%d mips=%d",
             IsTextureValid(quad), quad.width, quad.height, quad.mipmaps,
             IsTextureValid(npot), npot.width, npot.height, npot.mipmaps,
             IsTextureValid(mipdot), mipdot.mipmaps);

    const Color bg = { 20, 20, 30, 255 };
    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(bg);
        /* POT swizzled: red top-left quadrant under the pixel0 probe. */
        DrawTexturePro(quad, (Rectangle){ 2, 2, 28, 28 }, (Rectangle){ 0, 0, 60, 60 },
                       (Vector2){ 0, 0 }, 0.0f, WHITE);
        /* NPOT linear: magenta top-left quadrant under probe_100_100. */
        DrawTexturePro(npot, (Rectangle){ 2, 2, 16, 8 }, (Rectangle){ 70, 70, 60, 60 },
                       (Vector2){ 0, 0 }, 0.0f, WHITE);
        /* POT swizzled: blue bottom-left quadrant under center. */
        DrawTexturePro(quad, (Rectangle){ 2, 34, 28, 28 }, (Rectangle){ 450, 242, 60, 60 },
                       (Vector2){ 0, 0 }, 0.0f, WHITE);
        /* NPOT linear: orange bottom-right quadrant under probe_700_400. */
        DrawTexturePro(npot, (Rectangle){ 22, 14, 16, 8 }, (Rectangle){ 670, 370, 60, 60 },
                       (Vector2){ 0, 0 }, 0.0f, WHITE);
        /* 4x minified copies centred on the extra probes (mip selection).
         * Dest is placed at fractional coordinates so probe_240_420 samples the centre
         * of a level-0 texel (white if mip 0 is used) vs the averaged mip levels (~64). */
        DrawTexturePro(mipdot, (Rectangle){ 0, 0, 64, 64 },
                       (Rectangle){ 231.875f, 411.875f, 16, 16 },
                       (Vector2){ 0, 0 }, 0.0f, WHITE);
        DrawTexturePro(npot, (Rectangle){ 0, 0, 40, 24 }, (Rectangle){ 752, 142, 16, 16 },
                       (Vector2){ 0, 0 }, 0.0f, WHITE);
        EndDrawing();
    }

    UnloadTexture(quad);
    UnloadTexture(npot);
    UnloadTexture(mipdot);
    TraceLog(LOG_INFO, "textures_basic: unloaded (quad valid=%d npot valid=%d)",
             IsTextureValid(quad), IsTextureValid(npot));
    v2d_request_close();
    CloseWindow();
    return 0;
}
