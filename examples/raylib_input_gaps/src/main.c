#include <raylib.h>
#include <v2d.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <psp2/kernel/processmgr.h>

unsigned int _newlib_heap_size_user = 64u * 1024u * 1024u;
const unsigned int sceUserMainThreadStackSize = 1u * 1024u * 1024u;

static int g_pass;
static int g_fail;

static void check(const char *name, int ok)
{
    if (ok) {
        g_pass++;
        TraceLog(LOG_INFO, "INPUTGAPS PASS %s", name);
    } else {
        g_fail++;
        TraceLog(LOG_ERROR, "INPUTGAPS FAIL %s", name);
    }
}

static int vec_near(Vector2 v, float x, float y)
{
    return fabsf(v.x - x) < 0.01f && fabsf(v.y - y) < 0.01f;
}

int main(void)
{
    InitWindow(960, 544, "v2d raylib_input_gaps");
    if (!IsWindowReady()) return 1;
    SetTargetFPS(60);

    check("enum_values", MOUSE_LEFT_BUTTON == MOUSE_BUTTON_LEFT &&
                             GESTURE_TAP == 1 && GESTURE_PINCH_OUT == 512 &&
                             MOUSE_CURSOR_NOT_ALLOWED == 10);

    /* ---- S17-T0: input helpers ---- */
    check("key_name", strcmp(GetKeyName(KEY_SPACE), "space") == 0 &&
                          strcmp(GetKeyName(KEY_Z), "z") == 0 &&
                          strcmp(GetKeyName(KEY_ESCAPE), "escape") == 0 &&
                          strcmp(GetKeyName(KEY_LEFT_SHIFT), "left shift") == 0 &&
                          strcmp(GetKeyName(KEY_NULL), "") == 0);
    check("key_repeat_idle", !IsKeyPressedRepeat(KEY_SPACE));
    check("char_empty", GetCharPressed() == 0);
    check("gamepad_mappings", SetGamepadMappings("03000000000000000000000000000000,test") == 0);
    SetGamepadVibration(0, 1.0f, 1.0f, 0.1f); /* internal pad: no actuator */
    SetGamepadVibration(1, 0.5f, 0.5f, 0.05f); /* paired controller path */
    SetGamepadVibration(1, 0.0f, 0.0f, 0.0f);
    check("vibration_callable", 1);

    /* ---- S17-T1: virtual mouse + cursor ---- */
    {
        SetMousePosition(100, 120);
        check("mouse_set_position", GetMouseX() == 100 && GetMouseY() == 120 &&
                                        vec_near(GetMousePosition(), 100.0f, 120.0f));
        check("mouse_delta_reset", vec_near(GetMouseDelta(), 0.0f, 0.0f));
        check("mouse_buttons_idle", !IsMouseButtonDown(MOUSE_BUTTON_LEFT) &&
                                        !IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
                                        !IsMouseButtonReleased(MOUSE_BUTTON_LEFT) &&
                                        IsMouseButtonUp(MOUSE_BUTTON_LEFT) &&
                                        !IsMouseButtonDown(-1) && !IsMouseButtonUp(99));
        check("mouse_wheel_zero", GetMouseWheelMove() == 0.0f &&
                                      vec_near(GetMouseWheelMoveV(), 0.0f, 0.0f));
        SetMouseOffset(10, 20);
        SetMouseScale(0.5f, 0.5f);
        check("mouse_offset_scale", GetMouseX() == 55 && GetMouseY() == 70);
        SetMouseOffset(0, 0);
        SetMouseScale(1.0f, 1.0f);
        SetMousePosition(480, 272);
        check("mouse_position_restore", GetMouseX() == 480 && GetMouseY() == 272);

        check("cursor_default", !IsCursorHidden() && IsCursorOnScreen());
        HideCursor();
        check("cursor_hide", IsCursorHidden());
        ShowCursor();
        check("cursor_show", !IsCursorHidden());
        DisableCursor();
        check("cursor_disable", IsCursorHidden());
        EnableCursor();
        check("cursor_enable", !IsCursorHidden());
        SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
        SetMouseCursor(99);
        SetMousePosition(-5, -5);
        int off = !IsCursorOnScreen();
        SetMousePosition(480, 272);
        check("cursor_on_screen", off && IsCursorOnScreen());
    }

    /* ---- S17-T2: in-process clipboard ---- */
    {
        SetClipboardText("v2d clipboard");
        check("clipboard_text", strcmp(GetClipboardText(), "v2d clipboard") == 0);
        SetClipboardText(NULL);
        check("clipboard_clear", GetClipboardText() != NULL && GetClipboardText()[0] == '\0');
        SetClipboardText("hello clipboard");

        check("clipboard_image_invalid", !SetClipboardImage((Image){ 0 }));
        Image img = GenImageColor(4, 4, (Color){ 12, 34, 56, 255 });
        check("clipboard_image_set", SetClipboardImage(img));
        Image got = GetClipboardImage();
        check("clipboard_image_get", IsImageValid(got) && got.width == 4 && got.height == 4 &&
                                         got.data != img.data &&
                                         memcmp(got.data, img.data, 64) == 0);
        UnloadImage(got);
        UnloadImage(img);
    }

    /* ---- S17-T3: gestures (defaults/getters with no touch) ---- */
    {
        check("gesture_default_none", GetGestureDetected() == GESTURE_NONE &&
                                          !IsGestureDetected(GESTURE_TAP) &&
                                          !IsGestureDetected(GESTURE_DRAG));
        check("gesture_getters", GetGestureHoldDuration() == 0.0f &&
                                     vec_near(GetGestureDragVector(), 0.0f, 0.0f) &&
                                     GetGestureDragAngle() == 0.0f &&
                                     vec_near(GetGesturePinchVector(), 0.0f, 0.0f) &&
                                     GetGesturePinchAngle() == 0.0f);
        SetGesturesEnabled(GESTURE_TAP);
        check("gesture_enable_flags", !IsGestureDetected(GESTURE_TAP));
        SetGesturesEnabled(0x3FF);
    }

    /* ---- S17-T4: window/event stubs keep the fixed 960x544 screen ---- */
    {
        SetWindowSize(800, 600);
        SetWindowPosition(10, 20);
        SetWindowMinSize(320, 240);
        SetWindowMaxSize(1280, 720);
        SetWindowMonitor(0);
        SetWindowOpacity(0.5f);
        SetWindowState(FLAG_WINDOW_UNFOCUSED);
        int unfocused = !IsWindowFocused();
        SetWindowFocused();
        EnableEventWaiting();
        DisableEventWaiting();
        check("window_fixed_screen", GetScreenWidth() == 960 && GetScreenHeight() == 544 &&
                                         unfocused && IsWindowFocused());
    }

    TraceLog(LOG_INFO,
             "INPUTGAPS manual: touch = virtual mouse (1/2/3 fingers = L/R/M buttons), "
             "tap/drag/hold/swipe/pinch gestures in HUD; PS TV paired controller vibration");

    for (int frame = 0; frame < 120 && !WindowShouldClose(); frame++) {
        if (frame == 20) TakeScreenshot("input_gaps.png");
        Vector2 mp = GetMousePosition();
        BeginDrawing();
        ClearBackground((Color){ 16, 16, 24, 255 });
        DrawText("v2d S17 WINDOW / INPUT / DESKTOP GAPS", 24, 24, 28, RAYWHITE);
        DrawText(TextFormat("PASS %d  FAIL %d", g_pass, g_fail), 24, 76, 24,
                 g_fail ? RED : GREEN);
        DrawText(TextFormat("mouse %d,%d  delta %.1f,%.1f  L %d  R %d  M %d",
                            GetMouseX(), GetMouseY(), GetMouseDelta().x, GetMouseDelta().y,
                            IsMouseButtonDown(MOUSE_BUTTON_LEFT),
                            IsMouseButtonDown(MOUSE_BUTTON_RIGHT),
                            IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)),
                 24, 124, 20, SKYBLUE);
        DrawText(TextFormat("touches %d  gesture 0x%x  hold %.2f  drag %.2f,%.2f  pinch %.2f,%.2f",
                            GetTouchPointCount(), GetGestureDetected(), GetGestureHoldDuration(),
                            GetGestureDragVector().x, GetGestureDragVector().y,
                            GetGesturePinchVector().x, GetGesturePinchVector().y),
                 24, 162, 18, LIGHTGRAY);
        DrawText(TextFormat("clipboard: %s  cursor hidden %d", GetClipboardText(),
                            IsCursorHidden()),
                 24, 200, 18, LIGHTGRAY);
        DrawText("Touch/drag/pinch to exercise mouse + gestures; PS TV pads can vibrate.",
                 24, 270, 18, YELLOW);
        EndDrawing();
    }

    TraceLog(LOG_INFO, "INPUTGAPS SUMMARY pass=%d fail=%d", g_pass, g_fail);
    v2d_request_close();
    CloseWindow();
    TraceLog(LOG_INFO, "INPUTGAPS shutdown complete");
    return g_fail ? 1 : 0;
}
