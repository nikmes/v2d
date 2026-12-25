#include <raylib.h>
#include <v2d.h>

#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d hello_scissor");
    if (!IsWindowReady()) return 1;

    SetTargetFPS(60);
    const Color red = { 255, 0, 0, 255 };
    const Color blue = { 0, 0, 255, 255 };

    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(BLACK);
        DrawRectangle(0, 0, 960, 544, red);
        BeginScissorMode(200, 100, 300, 200);
        DrawRectangle(0, 0, 960, 544, blue);
        EndScissorMode();
        EndDrawing();
    }

    v2d_request_close();
    CloseWindow();
    return 0;
}
