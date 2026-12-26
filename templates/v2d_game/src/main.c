#include <raylib.h>
#include <v2d.h>

#ifndef GAME_PROFILING
#define GAME_PROFILING 0
#endif

int main(void)
{
    InitWindow(960, 544, "my v2d game");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    const Color bg = { 18, 20, 30, 255 };
    int show_hud = GAME_PROFILING ? 1 : 0;
    for (int frame = 0; frame < 600 && !WindowShouldClose(); frame++) {
        BeginDrawing();
        ClearBackground(bg);
        DrawText("Hello from v2d!", 40, 40, 32, RAYWHITE);
        DrawRectangleRounded((Rectangle){ 40, 120, 320, 160 }, 0.3f, 8, BLUE);
        DrawCircleV((Vector2){ 600, 260 }, 80.0f, RED);
        DrawFPS(10, 10);
#if GAME_PROFILING
        if (IsKeyPressed(KEY_TAB)) show_hud = !show_hud;
        if (show_hud) v2d_prof_draw_hud(96, 8);
#endif
        EndDrawing();
    }
#if GAME_PROFILING
    v2d_prof_log();
#endif
    CloseWindow();
    return 0;
}
