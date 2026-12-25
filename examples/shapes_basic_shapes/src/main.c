#include <raylib.h>
#include <v2d.h>

#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d shapes basic shapes");
    if (!IsWindowReady()) return 1;

    SetTargetFPS(60);
    float rotation = 0.0f;

    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        rotation += 0.2f;

        BeginDrawing();
        ClearBackground(RAYWHITE);

        DrawCircle(960 / 5, 120, 35, DARKBLUE);
        DrawCircleGradient((Vector2){ 960 / 5.0f, 220.0f }, 60, GREEN, SKYBLUE);
        DrawCircleLines(960 / 5, 340, 80, DARKBLUE);
        DrawEllipse(960 / 5, 450, 25, 20, YELLOW);
        DrawEllipseLines(960 / 5, 450, 30, 25, YELLOW);

        DrawRectangle(960 / 4 * 2 - 60, 100, 120, 60, RED);
        DrawRectangleGradientH(960 / 4 * 2 - 90, 170, 180, 130, MAROON, GOLD);
        DrawRectangleLines(960 / 4 * 2 - 40, 320, 80, 60, ORANGE);

        DrawTriangle((Vector2){ 960 / 4.0f * 3, 80.0f },
                     (Vector2){ 960 / 4.0f * 3 - 60.0f, 150.0f },
                     (Vector2){ 960 / 4.0f * 3 + 60.0f, 150.0f }, VIOLET);
        DrawTriangleLines((Vector2){ 960 / 4.0f * 3, 160.0f },
                          (Vector2){ 960 / 4.0f * 3 - 20.0f, 230.0f },
                          (Vector2){ 960 / 4.0f * 3 + 20.0f, 230.0f }, DARKBLUE);

        DrawPoly((Vector2){ 960 / 4.0f * 3, 380.0f }, 6, 80, rotation, BROWN);
        DrawPolyLines((Vector2){ 960 / 4.0f * 3, 380.0f }, 6, 90, rotation, BROWN);
        DrawPolyLinesEx((Vector2){ 960 / 4.0f * 3, 380.0f }, 6, 85, rotation, 6, BEIGE);

        DrawLine(18, 42, 960 - 18, 42, BLACK);
        EndDrawing();
    }

    v2d_request_close();
    CloseWindow();
    return 0;
}
