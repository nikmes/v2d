#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raylib.h"
#include "v2d.h"
#include "v2d_input.h"

static int s_failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            s_failures++;                                                    \
        }                                                                    \
    } while (0)

static V2dInputRaw make_raw(uint64_t ts)
{
    V2dInputRaw r;
    memset(&r, 0, sizeof(r));
    r.timestamp_us = ts;
    r.port[0].ready = 1;
    r.port[0].lx = r.port[0].ly = r.port[0].rx = r.port[0].ry = 128;
    return r;
}

/* One complete polled frame: frame_begin -> update -> frame_end. */
static void feed(V2dInputRaw *r, uint64_t ts)
{
    r->timestamp_us = ts;
    CHECK(v2d__input_frame_begin() == 1);
    v2d__input_update(r);
    v2d__input_frame_end();
}

static float nearf(float a, float b)
{
    float d = a - b;
    if (d < 0) d = -d;
    return d < 1e-4f;
}

int main(void)
{
    /* Enum values match raylib 6.2. */
    CHECK(KEY_NULL == 0 && KEY_SPACE == 32 && KEY_ESCAPE == 256 && KEY_TAB == 258);
    CHECK(KEY_BACKSPACE == 259 && KEY_RIGHT == 262 && KEY_UP == 265);
    CHECK(KEY_LEFT_SHIFT == 340 && KEY_LEFT_CONTROL == 341 && KEY_RIGHT_CONTROL == 345);
    CHECK(GAMEPAD_BUTTON_UNKNOWN == 0 && GAMEPAD_BUTTON_LEFT_FACE_UP == 1);
    CHECK(GAMEPAD_BUTTON_RIGHT_FACE_DOWN == 7 && GAMEPAD_BUTTON_RIGHT_FACE_LEFT == 8);
    CHECK(GAMEPAD_BUTTON_LEFT_TRIGGER_1 == 9 && GAMEPAD_BUTTON_LEFT_TRIGGER_2 == 10);
    CHECK(GAMEPAD_BUTTON_MIDDLE_LEFT == 13 && GAMEPAD_BUTTON_MIDDLE_RIGHT == 15);
    CHECK(GAMEPAD_BUTTON_LEFT_THUMB == 16 && GAMEPAD_BUTTON_RIGHT_THUMB == 17);
    CHECK(GAMEPAD_AXIS_LEFT_X == 0 && GAMEPAD_AXIS_RIGHT_Y == 3 &&
          GAMEPAD_AXIS_LEFT_TRIGGER == 4 && GAMEPAD_AXIS_RIGHT_TRIGGER == 5);

    /* Every physical pad bit maps to its KEY_ and GAMEPAD_BUTTON_ in both directions. */
    {
        struct {
            uint32_t pad;
            int key;
            int gb;
        } map[] = {
            { V2D_PAD_START, KEY_ESCAPE, GAMEPAD_BUTTON_MIDDLE_RIGHT },
            { V2D_PAD_SELECT, KEY_TAB, GAMEPAD_BUTTON_MIDDLE_LEFT },
            { V2D_PAD_UP, KEY_UP, GAMEPAD_BUTTON_LEFT_FACE_UP },
            { V2D_PAD_RIGHT, KEY_RIGHT, GAMEPAD_BUTTON_LEFT_FACE_RIGHT },
            { V2D_PAD_DOWN, KEY_DOWN, GAMEPAD_BUTTON_LEFT_FACE_DOWN },
            { V2D_PAD_LEFT, KEY_LEFT, GAMEPAD_BUTTON_LEFT_FACE_LEFT },
            { V2D_PAD_CROSS, KEY_SPACE, GAMEPAD_BUTTON_RIGHT_FACE_DOWN },
            { V2D_PAD_CIRCLE, KEY_BACKSPACE, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT },
            { V2D_PAD_SQUARE, KEY_Z, GAMEPAD_BUTTON_RIGHT_FACE_LEFT },
            { V2D_PAD_TRIANGLE, KEY_X, GAMEPAD_BUTTON_RIGHT_FACE_UP },
            { V2D_PAD_L1, KEY_Q, GAMEPAD_BUTTON_LEFT_TRIGGER_1 },
            { V2D_PAD_R1, KEY_E, GAMEPAD_BUTTON_RIGHT_TRIGGER_1 },
            { V2D_PAD_L2, KEY_LEFT_SHIFT, GAMEPAD_BUTTON_LEFT_TRIGGER_2 },
            { V2D_PAD_R2, KEY_RIGHT_SHIFT, GAMEPAD_BUTTON_RIGHT_TRIGGER_2 },
            { V2D_PAD_L3, KEY_LEFT_CONTROL, GAMEPAD_BUTTON_LEFT_THUMB },
            { V2D_PAD_R3, KEY_RIGHT_CONTROL, GAMEPAD_BUTTON_RIGHT_THUMB },
        };
        for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
            v2d__input_init();
            V2dInputRaw r = make_raw(100);
            r.port[0].pad = map[i].pad;
            feed(&r, 100);
            CHECK(IsKeyDown(map[i].key));
            CHECK(IsKeyPressed(map[i].key));
            CHECK(!IsKeyReleased(map[i].key));
            CHECK(!IsKeyUp(map[i].key));
            CHECK(IsGamepadAvailable(0));
            CHECK(IsGamepadButtonDown(0, map[i].gb));
            CHECK(IsGamepadButtonPressed(0, map[i].gb));
            CHECK(GetGamepadButtonPressed() == map[i].gb);
            CHECK(GetKeyPressed() == map[i].key);
            CHECK(GetKeyPressed() == 0);
            /* Every other mapped key is up. */
            for (unsigned j = 0; j < sizeof(map) / sizeof(map[0]); j++) {
                if (j == i) continue;
                CHECK(!IsKeyDown(map[j].key));
                CHECK(!IsGamepadButtonDown(0, map[j].gb));
            }
            r.port[0].pad = 0;
            feed(&r, 200);
            CHECK(!IsKeyDown(map[i].key));
            CHECK(IsKeyReleased(map[i].key));
            CHECK(!IsKeyPressed(map[i].key));
            CHECK(IsKeyUp(map[i].key));
            CHECK(IsGamepadButtonReleased(0, map[i].gb));
            CHECK(IsGamepadButtonUp(0, map[i].gb));
            CHECK(!IsGamepadButtonDown(0, map[i].gb));
            CHECK(GetGamepadButtonPressed() == GAMEPAD_BUTTON_UNKNOWN);
        }
    }

    /* Out-of-range queries are safe and match raylib defaults. */
    v2d__input_init();
    {
        V2dInputRaw r = make_raw(1);
        feed(&r, 1);
        CHECK(!IsKeyPressed(0) && !IsKeyPressed(-1) && !IsKeyPressed(512) && !IsKeyPressed(999));
        CHECK(!IsKeyDown(0) && !IsKeyDown(-5) && !IsKeyDown(999));
        CHECK(!IsKeyReleased(0) && !IsKeyReleased(999));
        CHECK(!IsKeyUp(0) && !IsKeyUp(999));
        CHECK(!IsGamepadAvailable(-1) && !IsGamepadAvailable(4));
        CHECK(GetGamepadName(-1) == NULL && GetGamepadName(4) == NULL);
        CHECK(GetGamepadAxisCount(-1) == 0 && GetGamepadAxisCount(4) == 0);
        CHECK(GetGamepadAxisMovement(-1, 0) == 0.0f);
        CHECK(GetGamepadAxisMovement(0, -1) == 0.0f && GetGamepadAxisMovement(0, 6) == 0.0f);
        CHECK(!IsGamepadButtonPressed(0, -1) && !IsGamepadButtonPressed(0, 32));
        CHECK(!IsGamepadButtonDown(0, 0) && !IsGamepadButtonUp(0, 0));
        CHECK(!IsGamepadButtonReleased(0, 99));
        CHECK(GetGamepadButtonPressed() == 0);
        CHECK(GetGamepadName(0) != NULL && strcmp(GetGamepadName(0), "PS Vita") == 0);
        CHECK(GetGamepadAxisCount(0) == 6);
        CHECK(GetTouchPointCount() == 0);
        Vector2 p = GetTouchPosition(0);
        CHECK(p.x == 0.0f && p.y == 0.0f);
        Vector2 po = GetTouchPosition(8);
        CHECK(po.x == -1.0f && po.y == -1.0f);
        CHECK(GetTouchPointId(8) == -1);
        CHECK(GetTouchX() == 0 && GetTouchY() == 0);
    }

    /* Frame guard: in-frame re-poll keeps edges; between-frame poll owns the frame. */
    v2d__input_init();
    {
        V2dInputRaw r = make_raw(10);
        r.port[0].pad = V2D_PAD_CROSS;
        CHECK(v2d__input_frame_begin() == 1);
        v2d__input_update(&r);
        CHECK(IsKeyPressed(KEY_SPACE));
        CHECK(GetKeyPressed() == KEY_SPACE);
        /* Re-poll within the same frame against the same previous state. */
        v2d__input_update(&r);
        CHECK(IsKeyPressed(KEY_SPACE));
        CHECK(IsKeyDown(KEY_SPACE));
        v2d__input_frame_end();
        /* Still held next frame: down stays, press edge clears. */
        feed(&r, 15);
        CHECK(IsKeyDown(KEY_SPACE));
        CHECK(!IsKeyPressed(KEY_SPACE));
        CHECK(IsKeyUp(KEY_SPACE) == false);
        /* Between-frame poll: starts the next frame; BeginDrawing must not re-poll. */
        r.port[0].pad = V2D_PAD_CIRCLE;
        r.timestamp_us = 20;
        v2d__input_update(&r);
        CHECK(v2d__input_frame_begin() == 0);
        CHECK(IsKeyPressed(KEY_BACKSPACE));
        CHECK(IsKeyReleased(KEY_SPACE));
        CHECK(GetKeyPressed() == KEY_BACKSPACE);
        v2d__input_frame_end();
    }

    /* Key queue order follows the mapping table, empties, and caps at 16. */
    v2d__input_init();
    {
        V2dInputRaw r = make_raw(30);
        r.port[0].pad = V2D_PAD_CROSS | V2D_PAD_START | V2D_PAD_UP;
        feed(&r, 30);
        CHECK(GetKeyPressed() == KEY_ESCAPE);
        CHECK(GetKeyPressed() == KEY_UP);
        CHECK(GetKeyPressed() == KEY_SPACE);
        CHECK(GetKeyPressed() == 0);
        r.port[0].pad = 0;
        feed(&r, 31);
        r.port[0].pad = 0xFFFFu;
        feed(&r, 32);
        int n = 0;
        while (GetKeyPressed() != 0) n++;
        CHECK(n == 16);
    }

    /* Deadzone, clamp, signs and configuration. */
    v2d__input_init();
    {
        V2dInputRaw r = make_raw(40);
        r.port[0].lx = 128;
        feed(&r, 40);
        CHECK(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X) == 0.0f);
        r.port[0].lx = 148; /* 0.157 < 0.2 */
        feed(&r, 41);
        CHECK(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X) == 0.0f);
        r.port[0].lx = 168; /* 0.3137 */
        r.port[0].ly = 0;   /* -1.0039 -> clamp -1 (up) */
        r.port[0].rx = 255; /* 0.996 -> 1 */
        r.port[0].ry = 128;
        feed(&r, 42);
        CHECK(nearf(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X), 40.0f / 127.0f));
        CHECK(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y) == -1.0f);
        CHECK(nearf(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X), 1.0f));
        CHECK(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_Y) == 0.0f);
        v2d_set_input_deadzone(0.0f);
        r.port[0].lx = 140;
        feed(&r, 43);
        CHECK(nearf(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X), 12.0f / 127.0f));
        v2d_set_input_deadzone(5.0f); /* clamps to 0.9 */
        r.port[0].lx = 235;           /* 0.839 < 0.9 */
        feed(&r, 44);
        CHECK(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X) == 0.0f);
        v2d_set_input_deadzone(-1.0f); /* clamps to 0 */
        r.port[0].lx = 140;
        feed(&r, 45);
        CHECK(nearf(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X), 12.0f / 127.0f));
        v2d_set_input_deadzone(V2D_INPUT_DEADZONE_DEFAULT);
    }

    /* Triggers: released -1, pressed L2/R2 +1, analog raw maps -1..1. */
    v2d__input_init();
    {
        V2dInputRaw r = make_raw(50);
        feed(&r, 50);
        CHECK(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_TRIGGER) == -1.0f);
        CHECK(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_TRIGGER) == -1.0f);
        r.port[0].pad = V2D_PAD_L2 | V2D_PAD_R2;
        feed(&r, 51);
        CHECK(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_TRIGGER) == 1.0f);
        CHECK(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_TRIGGER) == 1.0f);
        r.port[0].pad = 0;
        r.port[0].lt = 128;
        r.port[0].rt = 255;
        feed(&r, 52);
        CHECK(nearf(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_TRIGGER),
                    -1.0f + 2.0f * (128.0f / 255.0f)));
        CHECK(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_TRIGGER) == 1.0f);
    }

    /* Multiple gamepads: port ready mask, names, per-gamepad buttons, keys stay port 0. */
    v2d__input_init();
    {
        V2dInputRaw r = make_raw(60);
        r.port[0].ready = 1;
        r.port[1].ready = 1;
        r.port[1].lx = 128;
        r.port[1].ly = 128;
        r.port[1].rx = 128;
        r.port[1].ry = 128;
        r.port[1].pad = V2D_PAD_CROSS;
        feed(&r, 60);
        CHECK(IsGamepadAvailable(0) && IsGamepadAvailable(1) && !IsGamepadAvailable(2));
        CHECK(strcmp(GetGamepadName(1), "PS TV controller") == 0);
        CHECK(GetGamepadName(2) == NULL);
        CHECK(GetGamepadAxisCount(1) == 6 && GetGamepadAxisCount(2) == 0);
        CHECK(IsGamepadButtonDown(1, GAMEPAD_BUTTON_RIGHT_FACE_DOWN));
        CHECK(!IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN));
        CHECK(!IsKeyDown(KEY_SPACE));
        CHECK(GetKeyPressed() == 0);
        CHECK(GetGamepadButtonPressed() == GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        const V2dInputState *st = v2d_input();
        CHECK(st != NULL);
        CHECK(st->gamepad_count == 2);
        CHECK(st->gamepad_ready_mask == 0x3u);
        CHECK(st->timestamp_us == 60);
        CHECK(st->pad_down == 0);
    }

    /* Touch: front mapping, ids, out-of-range, skewed panel, rear +16, order, cap, reset. */
    v2d__input_init();
    {
        V2dInputRaw r = make_raw(70);
        r.touch_count = 2;
        r.touch[0].panel = 0;
        r.touch[0].id = 0;
        r.touch[0].x = 960;
        r.touch[0].y = 544;
        r.touch[1].panel = 0;
        r.touch[1].id = 1;
        r.touch[1].x = 1919;
        r.touch[1].y = 1087;
        feed(&r, 70);
        CHECK(GetTouchPointCount() == 2);
        Vector2 p0 = GetTouchPosition(0);
        CHECK(p0.x == 480.0f && p0.y == 272.0f);
        Vector2 p1 = GetTouchPosition(1);
        CHECK(p1.x == 959.0f && p1.y == 543.0f);
        CHECK(GetTouchPointId(0) == 0 && GetTouchPointId(1) == 1);
        CHECK(GetTouchPointId(2) == -1);
        CHECK(GetTouchX() == 480 && GetTouchY() == 272);
        const V2dInputState *st = v2d_input();
        CHECK(st->touch_count == 2 && st->touch_id[1] == 1);

        /* Skewed panel active area. */
        v2d__input_set_touch_panel(0, 100, 299, 50, 149);
        r.touch_count = 1;
        r.touch[0].x = 200;
        r.touch[0].y = 50;
        feed(&r, 71);
        p0 = GetTouchPosition(0);
        CHECK(p0.x == 480.0f && p0.y == 0.0f);
        r.touch[0].x = 50; /* before active area -> clamp 0 */
        r.touch[0].y = 500; /* after -> clamp 543 */
        feed(&r, 72);
        p0 = GetTouchPosition(0);
        CHECK(p0.x == 0.0f && p0.y == 543.0f);
        r.touch[0].x = 299;
        r.touch[0].y = 100;
        feed(&r, 73);
        p0 = GetTouchPosition(0);
        CHECK(p0.x == 955.0f && p0.y == 272.0f);
        v2d__input_set_touch_panel(0, 0, 1919, 0, 1087);

        /* Rear touch appended with id + 16, always after front points. */
        CHECK(v2d__input_rear_enabled() == 0);
        v2d_set_rear_touch(1);
        CHECK(v2d__input_rear_enabled() == 1);
        r.touch_count = 2;
        r.touch[0].panel = 1;
        r.touch[0].id = 2;
        r.touch[0].x = 960;
        r.touch[0].y = 544;
        r.touch[1].panel = 0;
        r.touch[1].id = 1;
        r.touch[1].x = 480;
        r.touch[1].y = 272;
        feed(&r, 74);
        CHECK(GetTouchPointCount() == 2);
        CHECK(GetTouchPointId(0) == 1);
        CHECK(GetTouchPointId(1) == 18);
        Vector2 f0 = GetTouchPosition(0);
        CHECK(f0.x == 240.0f && f0.y == 136.0f);
        Vector2 r0 = GetTouchPosition(1);
        CHECK(r0.x == 480.0f && r0.y == 272.0f);
        v2d_set_rear_touch(0);
        CHECK(v2d__input_rear_enabled() == 0);

        /* 8-point cap. */
        r.touch_count = 10;
        for (int i = 0; i < 10; i++) {
            r.touch[i].panel = 0;
            r.touch[i].id = i;
            r.touch[i].x = i * 100;
            r.touch[i].y = i * 50;
        }
        feed(&r, 75);
        CHECK(GetTouchPointCount() == 8);
        CHECK(GetTouchPointId(7) == 7);
        CHECK(GetTouchPointId(8) == -1);

        /* Released: inactive slots reset. */
        r.touch_count = 0;
        feed(&r, 76);
        CHECK(GetTouchPointCount() == 0);
        Vector2 zero = GetTouchPosition(0);
        CHECK(zero.x == 0.0f && zero.y == 0.0f);
        CHECK(GetTouchPointId(0) == -1);
    }

    /* Exit key: default ESCAPE (START), KEY_NULL disables. */
    v2d__input_init();
    {
        V2dInputRaw r = make_raw(80);
        feed(&r, 80);
        CHECK(v2d__input_exit_requested() == 0);
        r.port[0].pad = V2D_PAD_CROSS;
        feed(&r, 81);
        CHECK(v2d__input_exit_requested() == 0);
        r.port[0].pad = V2D_PAD_START;
        feed(&r, 82);
        CHECK(v2d__input_exit_requested() == 1);
        SetExitKey(KEY_NULL);
        r.port[0].pad = 0;
        feed(&r, 83);
        r.port[0].pad = V2D_PAD_START;
        feed(&r, 84);
        CHECK(v2d__input_exit_requested() == 0);
        SetExitKey(KEY_ESCAPE);
        CHECK(v2d__input_exit_requested() == 1);
        r.port[0].pad = 0;
        feed(&r, 85);
        CHECK(v2d__input_exit_requested() == 0);
    }

    /* Snapshot extension reflects pad/axis/touch state. */
    v2d__input_init();
    {
        V2dInputRaw r = make_raw(90);
        r.port[0].pad = V2D_PAD_UP | V2D_PAD_CROSS;
        r.port[0].lx = 255;
        r.touch_count = 1;
        r.touch[0].panel = 0;
        r.touch[0].id = 5;
        r.touch[0].x = 480;
        r.touch[0].y = 272;
        feed(&r, 90);
        const V2dInputState *st = v2d_input();
        CHECK(st->pad_down == (V2D_PAD_UP | V2D_PAD_CROSS));
        CHECK(st->pad_pressed == (V2D_PAD_UP | V2D_PAD_CROSS));
        CHECK(st->pad_released == 0);
        CHECK(nearf(st->axis[GAMEPAD_AXIS_LEFT_X], 1.0f));
        CHECK(st->touch_count == 1 && st->touch_id[0] == 5);
        CHECK(st->touch_x[0] == 240.0f && st->touch_y[0] == 136.0f);
        r.port[0].pad = 0;
        feed(&r, 91);
        CHECK(st->pad_down == 0);
        CHECK(st->pad_pressed == 0);
        CHECK(st->pad_released == (V2D_PAD_UP | V2D_PAD_CROSS));
    }

    if (s_failures) {
        fprintf(stderr, "test_input: %d failure(s)\n", s_failures);
        return 1;
    }
    printf("test_input: ok\n");
    return 0;
}
