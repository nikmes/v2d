#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raylib.h"
#include "v2d.h"
#include "v2d_input.h"

static int s_failures;

void TraceLog(int logLevel, const char *text, ...)
{
    (void)logLevel;
    (void)text;
}

unsigned char *LoadFileData(const char *fileName, int *dataSize)
{
    (void)fileName;
    if (dataSize) *dataSize = 0;
    return NULL;
}

void UnloadFileData(unsigned char *data)
{
    (void)data;
}

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static float nearf(float a, float b)
{
    float d = a - b;
    if (d < 0) d = -d;
    return d < 1e-3f;
}

/* Strong hook overrides the weak platform hook to capture vibration calls. */
static int s_vib_calls;
static int s_vib_port;
static int s_vib_small;
static int s_vib_large;
static int s_vib_events[16][3];
static int s_vib_event_count;

void v2d__platform_set_vibration(int port, int small, int large)
{
    s_vib_calls++;
    s_vib_port = port;
    s_vib_small = small;
    s_vib_large = large;
    if (s_vib_event_count < 16) {
        s_vib_events[s_vib_event_count][0] = port;
        s_vib_events[s_vib_event_count][1] = small;
        s_vib_events[s_vib_event_count][2] = large;
        s_vib_event_count++;
    }
}

static V2dInputRaw make_raw(uint64_t ts)
{
    V2dInputRaw r;
    memset(&r, 0, sizeof(r));
    r.timestamp_us = ts;
    r.port[0].ready = 1;
    r.port[0].lx = r.port[0].ly = r.port[0].rx = r.port[0].ry = 128;
    return r;
}

static void feed(V2dInputRaw *r, uint64_t ts)
{
    r->timestamp_us = ts;
    CHECK(v2d__input_frame_begin() == 1);
    v2d__input_update(r);
    v2d__input_frame_end();
}

static void add_touch(V2dInputRaw *r, int id, int x, int y)
{
    if (r->touch_count >= V2D_INPUT_RAW_TOUCH) return;
    V2dInputTouchRaw *t = &r->touch[r->touch_count++];
    t->panel = 0;
    t->id = id;
    t->x = x;
    t->y = y;
}

int main(void)
{
    CHECK(MOUSE_BUTTON_LEFT == 0 && MOUSE_BUTTON_RIGHT == 1 && MOUSE_BUTTON_MIDDLE == 2);
    CHECK(MOUSE_LEFT_BUTTON == MOUSE_BUTTON_LEFT && MOUSE_RIGHT_BUTTON == MOUSE_BUTTON_RIGHT &&
          MOUSE_MIDDLE_BUTTON == MOUSE_BUTTON_MIDDLE);
    CHECK(MOUSE_CURSOR_DEFAULT == 0 && MOUSE_CURSOR_NOT_ALLOWED == 10);
    CHECK(GESTURE_NONE == 0 && GESTURE_TAP == 1 && GESTURE_DOUBLETAP == 2 &&
          GESTURE_HOLD == 4 && GESTURE_DRAG == 8 && GESTURE_SWIPE_RIGHT == 16 &&
          GESTURE_SWIPE_LEFT == 32 && GESTURE_SWIPE_UP == 64 && GESTURE_SWIPE_DOWN == 128 &&
          GESTURE_PINCH_IN == 256 && GESTURE_PINCH_OUT == 512);

    /* ---- key repeat, char queue, key names, mappings ---- */
    v2d__input_init();
    v2d__input_set_touch_panel(0, 0, 959, 0, 543);
    {
        V2dInputRaw r = make_raw(1000000);
        r.port[0].pad = V2D_PAD_CROSS;
        feed(&r, 1000000);
        CHECK(IsKeyDown(KEY_SPACE));
        CHECK(!IsKeyPressedRepeat(KEY_SPACE));
        CHECK(GetCharPressed() == ' ');
        CHECK(GetCharPressed() == 0);
        feed(&r, 1200000);
        CHECK(!IsKeyPressedRepeat(KEY_SPACE));
        feed(&r, 1500000);
        CHECK(IsKeyPressedRepeat(KEY_SPACE));
        feed(&r, 1550000);
        CHECK(!IsKeyPressedRepeat(KEY_SPACE));
        feed(&r, 1600000);
        CHECK(IsKeyPressedRepeat(KEY_SPACE));
        r.port[0].pad = 0;
        feed(&r, 1650000);
        CHECK(!IsKeyPressedRepeat(KEY_SPACE));
        CHECK(!IsKeyDown(KEY_SPACE));

        /* Char mapping for pad-mapped letters and controls. */
        v2d__input_init();
        r = make_raw(2000000);
        r.port[0].pad = V2D_PAD_SQUARE; /* KEY_Z */
        feed(&r, 2000000);
        CHECK(GetCharPressed() == 'z');
        r.port[0].pad = V2D_PAD_CIRCLE; /* KEY_BACKSPACE: no char */
        feed(&r, 2100000);
        CHECK(GetCharPressed() == 0);
        CHECK(GetKeyPressed() == KEY_BACKSPACE);
        r.port[0].pad = V2D_PAD_L1; /* KEY_Q */
        feed(&r, 2200000);
        CHECK(GetCharPressed() == 'q');
        r.port[0].pad = V2D_PAD_R1; /* KEY_E */
        feed(&r, 2300000);
        CHECK(GetCharPressed() == 'e');
        CHECK(GetCharPressed() == 0);
    }
    CHECK(strcmp(GetKeyName(KEY_SPACE), "space") == 0);
    CHECK(strcmp(GetKeyName(KEY_Z), "z") == 0);
    CHECK(strcmp(GetKeyName(KEY_ESCAPE), "escape") == 0);
    CHECK(strcmp(GetKeyName(KEY_LEFT_SHIFT), "left shift") == 0);
    CHECK(strcmp(GetKeyName(KEY_KP_1), "kp 1") == 0);
    CHECK(strcmp(GetKeyName(KEY_NULL), "") == 0);
    CHECK(strcmp(GetKeyName(9999), "") == 0);
    CHECK(SetGamepadMappings("03000000000000000000000000000000,test") == 0);
    CHECK(SetGamepadMappings(NULL) == 0);

    /* ---- vibration hook ---- */
    v2d__input_init();
    s_vib_calls = 0;
    s_vib_event_count = 0;
    {
        V2dInputRaw r = make_raw(1000000);
        feed(&r, 1000000);
        SetGamepadVibration(0, 1.0f, 1.0f, 0.5f); /* internal pad: ignored */
        CHECK(s_vib_calls == 0);
        SetGamepadVibration(1, 0.5f, 1.0f, 0.2f);
        CHECK(s_vib_calls == 1 && s_vib_port == 1 && s_vib_small == 255 && s_vib_large == 128);
        feed(&r, 1100000);
        CHECK(s_vib_calls == 1);
        feed(&r, 1200000);
        CHECK(s_vib_calls == 2 && s_vib_events[1][0] == 1 && s_vib_events[1][1] == 0 &&
              s_vib_events[1][2] == 0);
        SetGamepadVibration(2, -1.0f, 2.0f, 0.5f);
        CHECK(s_vib_calls == 3 && s_vib_port == 2 && s_vib_small == 255 && s_vib_large == 0);
        SetGamepadVibration(2, 1.0f, 1.0f, 0.0f); /* immediate stop */
        CHECK(s_vib_calls == 4 && s_vib_events[3][1] == 0 && s_vib_events[3][2] == 0);
        SetGamepadVibration(-1, 1.0f, 1.0f, 1.0f);
        SetGamepadVibration(4, 1.0f, 1.0f, 1.0f);
        CHECK(s_vib_calls == 4);
    }

    /* ---- virtual mouse + cursor ---- */
    v2d__input_init();
    v2d__input_set_touch_panel(0, 0, 959, 0, 543);
    {
        V2dInputRaw r = make_raw(3000000);
        feed(&r, 3000000);
        CHECK(GetMouseX() == 0 && GetMouseY() == 0);
        CHECK(!IsMouseButtonDown(MOUSE_BUTTON_LEFT));
        CHECK(IsMouseButtonUp(MOUSE_BUTTON_LEFT));
        CHECK(!IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
        CHECK(GetMouseWheelMove() == 0.0f);
        CHECK(GetMouseWheelMoveV().x == 0.0f && GetMouseWheelMoveV().y == 0.0f);
        CHECK(!IsMouseButtonDown(-1) && !IsMouseButtonDown(99));
        CHECK(!IsMouseButtonPressed(-1) && !IsMouseButtonUp(-1) && !IsMouseButtonReleased(-1));

        V2dInputRaw t = make_raw(3100000);
        add_touch(&t, 1, 100, 50);
        feed(&t, 3100000);
        CHECK(GetMouseX() == 100 && GetMouseY() == 50);
        CHECK(GetMousePosition().x == 100.0f && GetMousePosition().y == 50.0f);
        CHECK(nearf(GetMouseDelta().x, 100.0f) && nearf(GetMouseDelta().y, 50.0f));
        CHECK(IsMouseButtonDown(MOUSE_BUTTON_LEFT) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
        CHECK(!IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && !IsMouseButtonUp(MOUSE_BUTTON_LEFT));
        CHECK(!IsMouseButtonDown(MOUSE_BUTTON_RIGHT));

        feed(&t, 3200000); /* same touch held */
        CHECK(nearf(GetMouseDelta().x, 0.0f) && nearf(GetMouseDelta().y, 0.0f));
        CHECK(IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !IsMouseButtonPressed(MOUSE_BUTTON_LEFT));

        add_touch(&t, 2, 300, 200); /* second touch -> right button */
        add_touch(&t, 3, 400, 300); /* third -> middle */
        feed(&t, 3300000);
        CHECK(IsMouseButtonDown(MOUSE_BUTTON_RIGHT) && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT));
        CHECK(IsMouseButtonDown(MOUSE_BUTTON_MIDDLE) && IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE));
        CHECK(GetMouseX() == 100 && GetMouseY() == 50);
        CHECK(nearf(GetMouseDelta().x, 0.0f));

        /* move primary touch */
        t.touch[0].x = 120;
        t.touch[0].y = 60;
        feed(&t, 3400000);
        CHECK(nearf(GetMouseDelta().x, 20.0f) && nearf(GetMouseDelta().y, 10.0f));

        t.touch_count = 0;
        feed(&t, 3500000);
        CHECK(IsMouseButtonReleased(MOUSE_BUTTON_LEFT) &&
              IsMouseButtonReleased(MOUSE_BUTTON_RIGHT) &&
              IsMouseButtonReleased(MOUSE_BUTTON_MIDDLE));
        CHECK(!IsMouseButtonDown(MOUSE_BUTTON_LEFT) && IsMouseButtonUp(MOUSE_BUTTON_LEFT));
        CHECK(GetMouseX() == 120 && GetMouseY() == 60); /* retains last position */

        SetMouseOffset(10, 20);
        SetMouseScale(2.0f, 0.5f);
        CHECK(GetMouseX() == 260 && GetMouseY() == 40);
        SetMouseOffset(0, 0);
        SetMouseScale(1.0f, 1.0f);
        SetMousePosition(50, 70);
        CHECK(GetMouseX() == 50 && GetMouseY() == 70);
        CHECK(nearf(GetMouseDelta().x, 0.0f) && nearf(GetMouseDelta().y, 0.0f));

        /* Cursor state */
        CHECK(!IsCursorHidden());
        HideCursor();
        CHECK(IsCursorHidden());
        ShowCursor();
        CHECK(!IsCursorHidden());
        DisableCursor();
        CHECK(IsCursorHidden());
        EnableCursor();
        CHECK(!IsCursorHidden());
        CHECK(IsCursorOnScreen());
        SetMousePosition(-10, -10);
        CHECK(!IsCursorOnScreen());
        SetMousePosition(959, 543);
        CHECK(IsCursorOnScreen());
        SetMousePosition(960, 544);
        CHECK(!IsCursorOnScreen());
        SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
        SetMouseCursor(999);
    }

    /* ---- clipboard ---- */
    {
        SetClipboardText("hello");
        CHECK(strcmp(GetClipboardText(), "hello") == 0);
        char tmp[8] = "abc";
        SetClipboardText(tmp);
        strcpy(tmp, "zzz");
        CHECK(strcmp(GetClipboardText(), "abc") == 0);
        SetClipboardText(NULL);
        CHECK(GetClipboardText() != NULL && GetClipboardText()[0] == '\0');

        char *big = (char *)MemAlloc(70001);
        memset(big, 'a', 70000);
        big[70000] = '\0';
        SetClipboardText(big);
        CHECK(strlen(GetClipboardText()) == 65536);
        MemFree(big);
        SetClipboardText("");

        Image empty = GetClipboardImage();
        CHECK(empty.data == NULL);
        CHECK(!SetClipboardImage((Image){ 0 }));

        Image img = GenImageColor(2, 2, (Color){ 10, 20, 30, 255 });
        CHECK(SetClipboardImage(img));
        Image got = GetClipboardImage();
        CHECK(IsImageValid(got) && got.width == 2 && got.height == 2 && got.data != img.data);
        CHECK(memcmp(got.data, img.data, 16) == 0);
        ((unsigned char *)img.data)[0] = 0xEE;
        Image got2 = GetClipboardImage();
        CHECK(((unsigned char *)got2.data)[0] == 10); /* clipboard copy independent */
        UnloadImage(got);
        UnloadImage(got2);
        UnloadImage(img);

        int dummy = 0;
        Image huge = { 0 };
        huge.width = 3000;
        huge.height = 2000;
        huge.mipmaps = 1;
        huge.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
        huge.data = &dummy;
        CHECK(!SetClipboardImage(huge));
    }

    /* ---- gestures ---- */
    {
        V2dInputRaw r;
        v2d__input_init();
        v2d__input_set_touch_panel(0, 0, 959, 0, 543);

        /* Tap: down at t=0, up at t=0.05 -> TAP, resets next frame. */
        r = make_raw(0);
        add_touch(&r, 1, 100, 100);
        feed(&r, 0);
        r = make_raw(50000);
        feed(&r, 50000);
        CHECK(GetGestureDetected() == GESTURE_TAP);
        CHECK(IsGestureDetected(GESTURE_TAP));
        CHECK(!IsGestureDetected(GESTURE_DRAG));
        r = make_raw(60000);
        feed(&r, 60000);
        CHECK(GetGestureDetected() == GESTURE_NONE);

        /* Double tap within 0.3 s and 0.03 normalized range (~29 px). */
        v2d__input_init();
        v2d__input_set_touch_panel(0, 0, 959, 0, 543);
        r = make_raw(0);
        add_touch(&r, 1, 100, 100);
        feed(&r, 0);
        r = make_raw(40000);
        feed(&r, 40000);
        CHECK(GetGestureDetected() == GESTURE_TAP);
        r = make_raw(80000);
        add_touch(&r, 2, 105, 102);
        feed(&r, 80000);
        r = make_raw(120000);
        feed(&r, 120000);
        CHECK(GetGestureDetected() == GESTURE_DOUBLETAP);
        CHECK(IsGestureDetected(GESTURE_DOUBLETAP));

        /* Hold after 0.6 s, duration reported. */
        v2d__input_init();
        v2d__input_set_touch_panel(0, 0, 959, 0, 543);
        r = make_raw(0);
        add_touch(&r, 1, 200, 200);
        feed(&r, 0);
        r = make_raw(300000);
        add_touch(&r, 1, 200, 200);
        feed(&r, 300000);
        CHECK(GetGestureDetected() == GESTURE_NONE);
        r = make_raw(700000);
        add_touch(&r, 1, 200, 200);
        feed(&r, 700000);
        CHECK(GetGestureDetected() == GESTURE_HOLD);
        CHECK(nearf(GetGestureHoldDuration(), 0.7f));
        r = make_raw(750000);
        feed(&r, 750000);
        CHECK(GetGestureDetected() == GESTURE_NONE); /* touch up */

        /* Drag: movement > 0.005 after 0.3 s. */
        v2d__input_init();
        v2d__input_set_touch_panel(0, 0, 959, 0, 543);
        r = make_raw(0);
        add_touch(&r, 1, 100, 100);
        feed(&r, 0);
        r = make_raw(350000);
        add_touch(&r, 1, 120, 100);
        feed(&r, 350000);
        CHECK(GetGestureDetected() == GESTURE_DRAG);
        Vector2 dv = GetGestureDragVector();
        CHECK(nearf(dv.x, 20.0f / 960.0f) && nearf(dv.y, 0.0f));
        CHECK(GetGestureDragAngle() >= 0.0f);
        r = make_raw(450000);
        feed(&r, 450000);
        CHECK(GetGestureDetected() == GESTURE_NONE);

        /* Swipe right quickly (< 0.3 s drag threshold). */
        v2d__input_init();
        v2d__input_set_touch_panel(0, 0, 959, 0, 543);
        r = make_raw(0);
        add_touch(&r, 1, 100, 100);
        feed(&r, 0);
        r = make_raw(100000);
        add_touch(&r, 1, 300, 100);
        feed(&r, 100000);
        r = make_raw(110000);
        feed(&r, 110000);
        CHECK(GetGestureDetected() == GESTURE_SWIPE_RIGHT);
        r = make_raw(120000);
        feed(&r, 120000);
        CHECK(GetGestureDetected() == GESTURE_NONE);

        /* Swipe up quickly. */
        v2d__input_init();
        v2d__input_set_touch_panel(0, 0, 959, 0, 543);
        r = make_raw(0);
        add_touch(&r, 1, 100, 300);
        feed(&r, 0);
        r = make_raw(100000);
        add_touch(&r, 1, 100, 100);
        feed(&r, 100000);
        r = make_raw(110000);
        feed(&r, 110000);
        CHECK(GetGestureDetected() == GESTURE_SWIPE_UP);

        /* Pinch out (two touches move apart). */
        v2d__input_init();
        v2d__input_set_touch_panel(0, 0, 959, 0, 543);
        r = make_raw(0);
        add_touch(&r, 1, 200, 200);
        add_touch(&r, 2, 400, 200);
        feed(&r, 0);
        r = make_raw(100000);
        add_touch(&r, 1, 160, 200);
        add_touch(&r, 2, 440, 200);
        feed(&r, 100000);
        CHECK(GetGestureDetected() == GESTURE_PINCH_OUT);
        Vector2 pv = GetGesturePinchVector();
        CHECK(pv.x > 0.0f && nearf(pv.y, 0.0f));

        /* Pinch in (two touches move closer). */
        v2d__input_init();
        v2d__input_set_touch_panel(0, 0, 959, 0, 543);
        r = make_raw(0);
        add_touch(&r, 1, 160, 200);
        add_touch(&r, 2, 440, 200);
        feed(&r, 0);
        r = make_raw(100000);
        add_touch(&r, 1, 200, 200);
        add_touch(&r, 2, 400, 200);
        feed(&r, 100000);
        CHECK(GetGestureDetected() == GESTURE_PINCH_IN);

        /* Enabled flags gate detection. */
        v2d__input_init();
        v2d__input_set_touch_panel(0, 0, 959, 0, 543);
        SetGesturesEnabled(0);
        r = make_raw(0);
        add_touch(&r, 1, 100, 100);
        feed(&r, 0);
        r = make_raw(50000);
        feed(&r, 50000);
        CHECK(GetGestureDetected() == GESTURE_NONE);
        CHECK(!IsGestureDetected(GESTURE_TAP));
        SetGesturesEnabled(GESTURE_TAP);
        /* current is still TAP internally; GetGestureDetected now reports it */
        CHECK(GetGestureDetected() == GESTURE_TAP);
        CHECK(IsGestureDetected(GESTURE_TAP));
        SetGesturesEnabled(0x3FF);
    }

    if (s_failures) {
        fprintf(stderr, "test_input_extras: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_input_extras: ok\n");
    return 0;
}
