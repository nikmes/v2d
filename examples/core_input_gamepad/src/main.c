/* S07 example: raylib gamepad + key queries, stick axes, edge logging. */
#include <raylib.h>
#include <v2d.h>
#include <psp2/kernel/processmgr.h>

static const int k_buttons[] = {
    GAMEPAD_BUTTON_RIGHT_FACE_UP, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT,
    GAMEPAD_BUTTON_RIGHT_FACE_DOWN, GAMEPAD_BUTTON_RIGHT_FACE_LEFT,
    GAMEPAD_BUTTON_LEFT_FACE_UP, GAMEPAD_BUTTON_LEFT_FACE_RIGHT,
    GAMEPAD_BUTTON_LEFT_FACE_DOWN, GAMEPAD_BUTTON_LEFT_FACE_LEFT,
    GAMEPAD_BUTTON_LEFT_TRIGGER_1, GAMEPAD_BUTTON_RIGHT_TRIGGER_1,
    GAMEPAD_BUTTON_LEFT_TRIGGER_2, GAMEPAD_BUTTON_RIGHT_TRIGGER_2,
    GAMEPAD_BUTTON_MIDDLE_LEFT, GAMEPAD_BUTTON_MIDDLE_RIGHT,
    GAMEPAD_BUTTON_LEFT_THUMB, GAMEPAD_BUTTON_RIGHT_THUMB
};
#define BUTTON_COUNT ((int)(sizeof(k_buttons) / sizeof(k_buttons[0])))

static void draw_button(int x, int y, int w, int h, int gamepad, int button, Color on)
{
    bool down = IsGamepadButtonDown(gamepad, button);
    DrawRectangle(x - 2, y - 2, w + 4, h + 4, down ? on : DARKGRAY);
    DrawRectangle(x, y, w, h, down ? WHITE : (Color){ 40, 44, 60, 255 });
}

int main(void)
{
    InitWindow(960, 544, "v2d core input gamepad");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    TraceLog(LOG_INFO, "input_gamepad: available(0)=%d name=%s axisCount=%d",
             IsGamepadAvailable(0), GetGamepadName(0) ? GetGamepadName(0) : "(null)",
             GetGamepadAxisCount(0));
    TraceLog(LOG_INFO, "input_gamepad: START exits by default (SetExitKey KEY_ESCAPE); press buttons and move sticks");

    bool down[BUTTON_COUNT];
    for (int i = 0; i < BUTTON_COUNT; i++) down[i] = false;
    const Color bg = { 18, 20, 30, 255 };
    const float stick_thresh = 0.5f;
    bool left_hi = false, right_hi = false;
    int last_axis_log = -1;

    for (int frame = 0; frame < 900 && !WindowShouldClose(); frame++) {
        const V2dInputState *st = v2d_input();
        int gamepad = 0;
        for (int i = 0; i < BUTTON_COUNT; i++) {
            int b = k_buttons[i];
            bool is_down = IsGamepadButtonDown(gamepad, b);
            if (is_down != down[i]) {
                TraceLog(LOG_INFO, "input_gamepad: %s button=%d keySpace=%d raw=0x%08X",
                         is_down ? "pressed" : "released", b, IsKeyPressed(KEY_SPACE),
                         st ? st->pad_down : 0);
                down[i] = is_down;
            }
        }
        float lx = GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_X);
        float ly = GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_LEFT_Y);
        float rx = GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_RIGHT_X);
        float ry = GetGamepadAxisMovement(gamepad, GAMEPAD_AXIS_RIGHT_Y);
        if ((lx * lx + ly * ly) > stick_thresh * stick_thresh) {
            if (!left_hi) {
                left_hi = true;
                TraceLog(LOG_INFO, "input_gamepad: left stick (%.2f, %.2f)", lx, ly);
            }
        } else if (left_hi && lx == 0.0f && ly == 0.0f) {
            left_hi = false;
            TraceLog(LOG_INFO, "input_gamepad: left stick centred");
        }
        if ((rx * rx + ry * ry) > stick_thresh * stick_thresh) {
            if (!right_hi) {
                right_hi = true;
                TraceLog(LOG_INFO, "input_gamepad: right stick (%.2f, %.2f)", rx, ry);
            }
        } else if (right_hi && rx == 0.0f && ry == 0.0f) {
            right_hi = false;
            TraceLog(LOG_INFO, "input_gamepad: right stick centred");
        }

        BeginDrawing();
        ClearBackground(bg);
        DrawText("v2d input: gamepad + key equivalents", 20, 16, 24, RAYWHITE);
        DrawText(TextFormat("gamepad0: %s  axisCount=%d  lastBtn=%d",
                            IsGamepadAvailable(0) ? "available" : "missing",
                            GetGamepadAxisCount(0), GetGamepadButtonPressed()),
                 20, 50, 20, GRAY);

        /* Face buttons. */
        draw_button(700, 70, 34, 34, gamepad, GAMEPAD_BUTTON_RIGHT_FACE_UP, GOLD);
        draw_button(746, 116, 34, 34, gamepad, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT, MAROON);
        draw_button(700, 162, 34, 34, gamepad, GAMEPAD_BUTTON_RIGHT_FACE_DOWN, LIME);
        draw_button(654, 116, 34, 34, gamepad, GAMEPAD_BUTTON_RIGHT_FACE_LEFT, SKYBLUE);
        /* D-pad. */
        draw_button(220, 100, 30, 30, gamepad, GAMEPAD_BUTTON_LEFT_FACE_UP, RED);
        draw_button(262, 142, 30, 30, gamepad, GAMEPAD_BUTTON_LEFT_FACE_RIGHT, RED);
        draw_button(220, 184, 30, 30, gamepad, GAMEPAD_BUTTON_LEFT_FACE_DOWN, RED);
        draw_button(178, 142, 30, 30, gamepad, GAMEPAD_BUTTON_LEFT_FACE_LEFT, RED);
        /* Shoulder / middle / thumb buttons. */
        draw_button(120, 44, 70, 24, gamepad, GAMEPAD_BUTTON_LEFT_TRIGGER_1, ORANGE);
        draw_button(770, 44, 70, 24, gamepad, GAMEPAD_BUTTON_RIGHT_TRIGGER_1, ORANGE);
        draw_button(120, 16, 70, 22, gamepad, GAMEPAD_BUTTON_LEFT_TRIGGER_2, ORANGE);
        draw_button(770, 16, 70, 22, gamepad, GAMEPAD_BUTTON_RIGHT_TRIGGER_2, ORANGE);
        draw_button(420, 100, 70, 26, gamepad, GAMEPAD_BUTTON_MIDDLE_LEFT, PINK);
        draw_button(510, 100, 70, 26, gamepad, GAMEPAD_BUTTON_MIDDLE_RIGHT, PINK);
        draw_button(420, 142, 50, 40, gamepad, GAMEPAD_BUTTON_LEFT_THUMB, VIOLET);
        draw_button(530, 142, 50, 40, gamepad, GAMEPAD_BUTTON_RIGHT_THUMB, VIOLET);

        /* Stick indicators. */
        DrawCircle(200, 400, 60, (Color){ 40, 44, 60, 255 });
        DrawCircle(200 + (int)(lx * 50.0f), 400 + (int)(ly * 50.0f), 16, SKYBLUE);
        DrawCircle(440, 400, 60, (Color){ 40, 44, 60, 255 });
        DrawCircle(440 + (int)(rx * 50.0f), 400 + (int)(ry * 50.0f), 16, GOLD);

        DrawText(TextFormat("axes %.2f %.2f %.2f %.2f", lx, ly, rx, ry), 20, 470, 20, GRAY);
        DrawText("D-pad arrows, Cross=SPACE, Circle=BACKSPACE, Square=Z, Triangle=X, L/R=Q/E, Select=Tab, Start=Esc (exit)",
                 20, 510, 16, DARKGRAY);
        EndDrawing();
        if (frame % 300 == 0 && last_axis_log != frame) {
            last_axis_log = frame;
            TraceLog(LOG_INFO, "input_gamepad: frame %d pad=0x%08X axis=(%.2f,%.2f,%.2f,%.2f) keySpace=%d",
                     frame, st ? st->pad_down : 0, lx, ly, rx, ry, IsKeyDown(KEY_SPACE));
        }
    }

    TraceLog(LOG_INFO, "input_gamepad: done (lastBtn=%d)", GetGamepadButtonPressed());
    v2d_request_close();
    CloseWindow();
    return 0;
}
