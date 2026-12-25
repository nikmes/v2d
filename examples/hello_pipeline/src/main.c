#include <raylib.h>
#include <v2d.h>

#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d hello_pipeline");
    if (!IsWindowReady()) return 1;

    SetTargetFPS(60);
    const Color clear = { 0x20, 0x60, 0xA0, 0xFF };

    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(clear);
        v2d_draw_quad(380.0f, 200.0f, 200.0f, 150.0f, 0xFF0000FFu);
        EndDrawing();
    }

    v2d_request_close();
    CloseWindow();
    return 0;
}
