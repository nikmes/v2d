#include <raylib.h>
#include <v2d.h>

#include <math.h>

#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d shapes camera 2d");
    if (!IsWindowReady()) return 1;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        float t = (float)frame * 0.02f;
        Camera2D camera = { 0 };
        camera.offset = (Vector2){ 480.0f, 272.0f };
        camera.target = (Vector2){ 0.0f, 0.0f };
        camera.rotation = 15.0f * sinf(t);
        camera.zoom = 1.0f + 0.5f * sinf(t * 0.7f);

        BeginDrawing();
        ClearBackground((Color){ 20, 20, 30, 255 });

        BeginMode2D(camera);
        DrawRectangle(-1000.0f, -1000.0f, 2000.0f, 2000.0f, (Color){ 35, 35, 45, 255 });
        for (int i = -1000; i <= 1000; i += 100) {
            DrawLine(i, -1000, i, 1000, (Color){ 60, 60, 80, 255 });
            DrawLine(-1000, i, 1000, i, (Color){ 60, 60, 80, 255 });
        }
        DrawCircleV((Vector2){ 220.0f, 0.0f }, 60.0f, GREEN);
        DrawRectangle(-320.0f, -80.0f, 100.0f, 100.0f, BLUE);
        DrawRectangle(-100.0f, -100.0f, 200.0f, 200.0f, (Color){ 255, 0, 0, 255 });
        EndMode2D();

        EndDrawing();
    }

    v2d_request_close();
    CloseWindow();
    return 0;
}
