#include <raylib.h>
#include <v2d.h>

#include <psp2/kernel/processmgr.h>

static void blend_cell(Rectangle rec, Color base, Color overlay, int mode)
{
    DrawRectangleRec(rec, base);
    BeginBlendMode(mode);
    DrawRectangleRec(rec, overlay);
    EndBlendMode();
}

int main(void)
{
    InitWindow(960, 544, "v2d shapes blend modes");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    const Color bg = { 20, 20, 30, 255 };
    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(bg);
        /* pixel0: ALPHA, white base + (200,100,50,128) overlay -> 0xFF98B1E3 */
        blend_cell((Rectangle){ 0, 0, 50, 50 }, WHITE, (Color){ 200, 100, 50, 128 }, BLEND_ALPHA);
        /* probe_100_100: ALPHA_PREMULTIPLY, same colours -> 0xFF98B1E3 */
        blend_cell((Rectangle){ 75, 75, 50, 50 }, WHITE, (Color){ 200, 100, 50, 128 },
                   BLEND_ALPHA_PREMULTIPLY);
        /* center: ADDITIVE, (100,100,100) + (100,50,25) -> 0xFF7D96C8 */
        blend_cell((Rectangle){ 455, 247, 50, 50 }, (Color){ 100, 100, 100, 255 },
                   (Color){ 100, 50, 25, 255 }, BLEND_ADDITIVE);
        /* probe_700_400: MULTIPLIED, (200,100,50) * (128,128,128) -> 0xFF193264 */
        blend_cell((Rectangle){ 675, 375, 50, 50 }, (Color){ 200, 100, 50, 255 },
                   (Color){ 128, 128, 128, 255 }, BLEND_MULTIPLIED);
        /* probe_240_420: ADD_COLORS, (100,100,100) + (50,60,70) -> 0xFFAAA096 */
        blend_cell((Rectangle){ 215, 395, 50, 50 }, (Color){ 100, 100, 100, 255 },
                   (Color){ 50, 60, 70, 255 }, BLEND_ADD_COLORS);
        /* probe_760_150: SUBTRACT_COLORS, (50,60,70) from (200,150,100) -> 0xFF1E5A96 */
        blend_cell((Rectangle){ 735, 125, 50, 50 }, (Color){ 50, 60, 70, 255 },
                   (Color){ 200, 150, 100, 255 }, BLEND_SUBTRACT_COLORS);
        /* EndBlendMode already restored ALPHA: opaque white marker (not probed). */
        DrawRectangle(400, 100, 30, 30, WHITE);
        EndDrawing();
    }

    v2d_request_close();
    CloseWindow();
    return 0;
}
