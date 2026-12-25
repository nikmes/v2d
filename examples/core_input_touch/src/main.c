/* S07 example: touch points with raylib touch queries; SELECT toggles rear panel. */
#include <raylib.h>
#include <v2d.h>
#include <psp2/kernel/processmgr.h>

int main(void)
{
    InitWindow(960, 544, "v2d core input touch");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);
    TraceLog(LOG_INFO, "input_touch: touch the screen; SELECT toggles rear touch (currently off)");

    int rear = 0;
    int last_count = -1;
    int last_id[8];
    int last_x[8], last_y[8];
    for (int i = 0; i < 8; i++) {
        last_id[i] = -999;
        last_x[i] = last_y[i] = -999;
    }
    const Color bg = { 18, 20, 30, 255 };

    for (int frame = 0; frame < 900 && !WindowShouldClose(); frame++) {
        if (IsKeyPressed(KEY_TAB)) { /* SELECT */
            rear = !rear;
            v2d_set_rear_touch(rear);
            TraceLog(LOG_INFO, "input_touch: rear touch %s", rear ? "on" : "off");
        }
        int count = GetTouchPointCount();
        int changed = (count != last_count);
        for (int i = 0; i < count && i < 8; i++) {
            Vector2 p = GetTouchPosition(i);
            int id = GetTouchPointId(i);
            if (id != last_id[i] || (int)p.x != last_x[i] || (int)p.y != last_y[i]) changed = 1;
        }
        if (changed) {
            last_count = count;
            TraceLog(LOG_INFO, "input_touch: count=%d", count);
            for (int i = 0; i < count && i < 8; i++) {
                Vector2 p = GetTouchPosition(i);
                int id = GetTouchPointId(i);
                last_id[i] = id;
                last_x[i] = (int)p.x;
                last_y[i] = (int)p.y;
                TraceLog(LOG_INFO, "input_touch: point[%d] id=%d pos=%.0f,%.0f", i, id, p.x, p.y);
            }
        }

        BeginDrawing();
        ClearBackground(bg);
        DrawText("v2d input: touch", 20, 16, 24, RAYWHITE);
        DrawText(TextFormat("points=%d  rear=%s  (SELECT toggles rear)", count, rear ? "on" : "off"),
                 20, 50, 20, GRAY);
        DrawRectangleLines(8, 84, 944, 452, DARKGRAY);
        for (int i = 0; i < count && i < 8; i++) {
            Vector2 p = GetTouchPosition(i);
            int id = GetTouchPointId(i);
            Color c = (id >= 16) ? GOLD : SKYBLUE;
            DrawCircle((int)p.x, (int)p.y, 26, Fade(c, 0.35f));
            DrawCircleLines((int)p.x, (int)p.y, 26, c);
            DrawText(TextFormat("%d", id), (int)p.x - 6, (int)p.y - 10, 20, WHITE);
        }
        EndDrawing();
    }

    v2d_set_rear_touch(0);
    v2d_request_close();
    CloseWindow();
    return 0;
}
