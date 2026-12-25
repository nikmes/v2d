/* Portable input snapshot: mapping, edges, deadzone, touch scaling, key queue. */
#include "v2d_input.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));

static void input_log(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

/* Physical pad bit -> raylib KEY_* and GAMEPAD_BUTTON_*. */
typedef struct V2dPadMap {
    uint32_t pad;
    int key;
    int gbutton;
} V2dPadMap;

static const V2dPadMap k_pad_map[] = {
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

#define PAD_MAP_COUNT (sizeof(k_pad_map) / sizeof(k_pad_map[0]))

typedef struct V2dPortState {
    int ready;
    uint32_t pad_down;
    uint32_t pad_pressed;
    uint32_t pad_released;
    uint32_t key_down[16];    /* 512 key bits */
    uint32_t key_pressed[16];
    uint32_t gb_down;
    uint32_t gb_pressed;
    uint32_t gb_released;
    float axis[6];
} V2dPortState;

static struct {
    int frame_open;
    int polled;
    int touch_panel_set[2];
    int touch_panel[2][4]; /* min_x, max_x, min_y, max_y */
    V2dPortState cur[V2D_INPUT_PORTS];
    V2dPortState prev[V2D_INPUT_PORTS];
    uint64_t timestamp_us;
    int touch_count;
    int touch_id[V2D_INPUT_MAX_TOUCH_POINTS];
    float touch_x[V2D_INPUT_MAX_TOUCH_POINTS];
    float touch_y[V2D_INPUT_MAX_TOUCH_POINTS];
    int key_queue[V2D_INPUT_KEY_QUEUE_MAX];
    int key_queue_count;
    int last_gamepad_button;
    int exit_key;
    float deadzone;
    int rear_enabled;
    V2dInputState pub;
} s;

static int key_bit_test(const uint32_t *bits, int key)
{
    if (key <= 0 || key >= 512) return 0;
    return (bits[key >> 5] >> (key & 31)) & 1u;
}

static void key_bit_set(uint32_t *bits, int key)
{
    if (key <= 0 || key >= 512) return;
    bits[key >> 5] |= 1u << (key & 31);
}

static uint32_t mapped_gb_mask(uint32_t pad)
{
    uint32_t mask = 0;
    for (size_t i = 0; i < PAD_MAP_COUNT; i++) {
        if ((pad & k_pad_map[i].pad) && k_pad_map[i].gbutton > 0 &&
            k_pad_map[i].gbutton < 32) {
            mask |= 1u << k_pad_map[i].gbutton;
        }
    }
    return mask;
}

void v2d__input_init(void)
{
    memset(&s, 0, sizeof(s));
    s.exit_key = KEY_ESCAPE;
    s.deadzone = V2D_INPUT_DEADZONE_DEFAULT;
    s.rear_enabled = 0;
    v2d__input_set_touch_panel(0, 0, 1919, 0, 1087);
    v2d__input_set_touch_panel(1, 0, 1919, 0, 1087);
    memset(&s.cur, 0, sizeof(s.cur));
    memset(&s.prev, 0, sizeof(s.prev));
    for (int i = 0; i < V2D_INPUT_MAX_TOUCH_POINTS; i++) s.touch_id[i] = -1;
}

void v2d__input_set_touch_panel(int panel, int min_x, int max_x, int min_y, int max_y)
{
    if (panel < 0 || panel > 1) return;
    s.touch_panel[panel][0] = min_x;
    s.touch_panel[panel][1] = max_x;
    s.touch_panel[panel][2] = min_y;
    s.touch_panel[panel][3] = max_y;
    s.touch_panel_set[panel] = (max_x > min_x && max_y > min_y) ? 1 : 0;
}

int v2d__input_frame_begin(void)
{
    if (s.frame_open) return s.polled ? 0 : 1;
    s.frame_open = 1;
    s.polled = 0;
    memcpy(s.prev, s.cur, sizeof(s.prev));
    return 1;
}

void v2d__input_frame_end(void)
{
    s.frame_open = 0;
    s.polled = 0;
}

int v2d__input_exit_requested(void)
{
    return s.exit_key != KEY_NULL && IsKeyPressed(s.exit_key);
}

int v2d__input_rear_enabled(void)
{
    return s.rear_enabled;
}

static float normalize_stick(uint8_t raw)
{
    float v = ((float)raw < 128.0f) ? (((float)raw - 128.0f) / 128.0f)
                                    : (((float)raw - 128.0f) / 127.0f);
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    if (fabsf(v) < s.deadzone) v = 0.0f;
    return v;
}

static float trigger_axis(uint8_t raw, int pressed)
{
    if (raw > 0) {
        float v = -1.0f + 2.0f * ((float)raw / 255.0f);
        if (v > 1.0f) v = 1.0f;
        if (v < -1.0f) v = -1.0f;
        return v;
    }
    return pressed ? 1.0f : -1.0f;
}

static int scale_touch(int value, int panel, int axis)
{
    int min = s.touch_panel[panel][axis == 0 ? 0 : 2];
    int max = s.touch_panel[panel][axis == 0 ? 1 : 3];
    int screen = (axis == 0) ? V2D_INPUT_SCREEN_W : V2D_INPUT_SCREEN_H;
    int out;
    if (s.touch_panel_set[panel]) {
        int span = max - min + 1;
        out = (value - min) * screen / span;
    } else {
        out = value / 2;
    }
    if (out < 0) out = 0;
    if (out >= screen) out = screen - 1;
    return out;
}

void v2d__input_update(const V2dInputRaw *raw)
{
    if (!raw) return;
    if (!s.frame_open) {
        s.frame_open = 1;
        s.polled = 0;
        memcpy(s.prev, s.cur, sizeof(s.prev));
    }

    s.timestamp_us = raw->timestamp_us;
    s.last_gamepad_button = GAMEPAD_BUTTON_UNKNOWN;
    s.key_queue_count = 0;

    for (int p = 0; p < V2D_INPUT_PORTS; p++) {
        V2dPortState *cur = &s.cur[p];
        const V2dPortState *prev = &s.prev[p];
        const V2dInputPortRaw *rp = &raw->port[p];
        memset(cur, 0, sizeof(*cur));
        if (!rp->ready) continue;
        cur->ready = 1;
        cur->pad_down = rp->pad;
        cur->pad_pressed = rp->pad & ~prev->pad_down;
        cur->pad_released = prev->pad_down & ~rp->pad;

        for (size_t i = 0; i < PAD_MAP_COUNT; i++) {
            const V2dPadMap *m = &k_pad_map[i];
            if (cur->pad_down & m->pad) key_bit_set(cur->key_down, m->key);
            if (cur->pad_pressed & m->pad) {
                key_bit_set(cur->key_pressed, m->key);
                if (p == 0 && s.key_queue_count < V2D_INPUT_KEY_QUEUE_MAX) {
                    s.key_queue[s.key_queue_count++] = m->key;
                }
            }
        }
        cur->gb_down = mapped_gb_mask(cur->pad_down);
        cur->gb_pressed = mapped_gb_mask(cur->pad_pressed);
        cur->gb_released = mapped_gb_mask(cur->pad_released);
        for (int b = 1; b < 32; b++) {
            if (cur->gb_pressed & (1u << b)) s.last_gamepad_button = b;
        }

        cur->axis[GAMEPAD_AXIS_LEFT_X] = normalize_stick(rp->lx);
        cur->axis[GAMEPAD_AXIS_LEFT_Y] = normalize_stick(rp->ly);
        cur->axis[GAMEPAD_AXIS_RIGHT_X] = normalize_stick(rp->rx);
        cur->axis[GAMEPAD_AXIS_RIGHT_Y] = normalize_stick(rp->ry);
        cur->axis[GAMEPAD_AXIS_LEFT_TRIGGER] =
            trigger_axis(rp->lt, (cur->pad_down & V2D_PAD_L2) != 0);
        cur->axis[GAMEPAD_AXIS_RIGHT_TRIGGER] =
            trigger_axis(rp->rt, (cur->pad_down & V2D_PAD_R2) != 0);
    }

    /* Touch: front reports first, rear appended with id + 16, capped at 8. */
    s.touch_count = 0;
    for (int i = 0; i < V2D_INPUT_MAX_TOUCH_POINTS; i++) {
        s.touch_id[i] = -1;
        s.touch_x[i] = 0.0f;
        s.touch_y[i] = 0.0f;
    }
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < raw->touch_count && i < V2D_INPUT_RAW_TOUCH; i++) {
            const V2dInputTouchRaw *t = &raw->touch[i];
            int panel = (t->panel == 1) ? 1 : 0;
            if (panel != pass) continue;
            if (s.touch_count >= V2D_INPUT_MAX_TOUCH_POINTS) break;
            int k = s.touch_count++;
            s.touch_id[k] = (panel == 1) ? (t->id + 16) : t->id;
            s.touch_x[k] = (float)scale_touch(t->x, panel, 0);
            s.touch_y[k] = (float)scale_touch(t->y, panel, 1);
        }
    }

    s.polled = 1;
    s.pub.timestamp_us = s.timestamp_us;
    s.pub.pad_down = s.cur[0].pad_down;
    s.pub.pad_pressed = s.cur[0].pad_pressed;
    s.pub.pad_released = s.cur[0].pad_released;
    for (int a = 0; a < 6; a++) s.pub.axis[a] = s.cur[0].axis[a];
    s.pub.touch_count = s.touch_count;
    s.pub.gamepad_count = 0;
    s.pub.gamepad_ready_mask = 0;
    for (int p = 0; p < V2D_INPUT_PORTS; p++) {
        if (s.cur[p].ready) {
            s.pub.gamepad_count++;
            s.pub.gamepad_ready_mask |= 1u << p;
        }
    }
    for (int i = 0; i < V2D_INPUT_MAX_TOUCH_POINTS; i++) {
        s.pub.touch_id[i] = s.touch_id[i];
        s.pub.touch_x[i] = s.touch_x[i];
        s.pub.touch_y[i] = s.touch_y[i];
    }
}

/* ---- public raylib 6.2 input API ---- */

bool IsKeyPressed(int key)
{
    if (key <= 0 || key >= 512) return false;
    return key_bit_test(s.cur[0].key_pressed, key) != 0;
}

bool IsKeyDown(int key)
{
    if (key <= 0 || key >= 512) return false;
    return key_bit_test(s.cur[0].key_down, key) != 0;
}

bool IsKeyReleased(int key)
{
    if (key <= 0 || key >= 512) return false;
    return (key_bit_test(s.prev[0].key_down, key) &&
            !key_bit_test(s.cur[0].key_down, key));
}

bool IsKeyUp(int key)
{
    if (key <= 0 || key >= 512) return false;
    return key_bit_test(s.cur[0].key_down, key) == 0;
}

int GetKeyPressed(void)
{
    if (s.key_queue_count <= 0) return 0;
    int value = s.key_queue[0];
    for (int i = 0; i < s.key_queue_count - 1; i++) s.key_queue[i] = s.key_queue[i + 1];
    s.key_queue[s.key_queue_count - 1] = 0;
    s.key_queue_count--;
    return value;
}

void SetExitKey(int key)
{
    s.exit_key = key;
}

bool IsGamepadAvailable(int gamepad)
{
    if (gamepad < 0 || gamepad >= V2D_INPUT_PORTS) return false;
    return s.cur[gamepad].ready != 0;
}

const char *GetGamepadName(int gamepad)
{
    if (gamepad < 0 || gamepad >= V2D_INPUT_PORTS) return NULL;
    if (!s.cur[gamepad].ready) return NULL;
    return (gamepad == 0) ? "PS Vita" : "PS TV controller";
}

bool IsGamepadButtonPressed(int gamepad, int button)
{
    if (gamepad < 0 || gamepad >= V2D_INPUT_PORTS || button < 0 || button >= 32) return false;
    if (!s.cur[gamepad].ready) return false;
    if (button == 0) return false;
    return (s.cur[gamepad].gb_pressed & (1u << button)) != 0;
}

bool IsGamepadButtonDown(int gamepad, int button)
{
    if (gamepad < 0 || gamepad >= V2D_INPUT_PORTS || button < 0 || button >= 32) return false;
    if (!s.cur[gamepad].ready) return false;
    if (button == 0) return false;
    return (s.cur[gamepad].gb_down & (1u << button)) != 0;
}

bool IsGamepadButtonReleased(int gamepad, int button)
{
    if (gamepad < 0 || gamepad >= V2D_INPUT_PORTS || button < 0 || button >= 32) return false;
    if (!s.cur[gamepad].ready) return false;
    if (button == 0) return false;
    return (s.cur[gamepad].gb_released & (1u << button)) != 0;
}

bool IsGamepadButtonUp(int gamepad, int button)
{
    if (gamepad < 0 || gamepad >= V2D_INPUT_PORTS || button < 0 || button >= 32) return false;
    if (!s.cur[gamepad].ready) return false;
    if (button == 0) return false;
    return (s.cur[gamepad].gb_down & (1u << button)) == 0;
}

int GetGamepadButtonPressed(void)
{
    return s.last_gamepad_button;
}

int GetGamepadAxisCount(int gamepad)
{
    if (gamepad < 0 || gamepad >= V2D_INPUT_PORTS) return 0;
    if (!s.cur[gamepad].ready) return 0;
    return 6;
}

float GetGamepadAxisMovement(int gamepad, int axis)
{
    if (gamepad < 0 || gamepad >= V2D_INPUT_PORTS || axis < 0 || axis >= 6) return 0.0f;
    if (!s.cur[gamepad].ready) {
        return (axis == GAMEPAD_AXIS_LEFT_TRIGGER || axis == GAMEPAD_AXIS_RIGHT_TRIGGER)
                   ? -1.0f
                   : 0.0f;
    }
    return s.cur[gamepad].axis[axis];
}

int GetTouchX(void)
{
    return (int)s.touch_x[0];
}

int GetTouchY(void)
{
    return (int)s.touch_y[0];
}

Vector2 GetTouchPosition(int index)
{
    Vector2 pos = { -1.0f, -1.0f };
    if (index >= 0 && index < V2D_INPUT_MAX_TOUCH_POINTS) {
        pos.x = s.touch_x[index];
        pos.y = s.touch_y[index];
    } else {
        input_log(LOG_WARNING, "INPUT: Required touch point out of range (Max touch points: %d)",
                  V2D_INPUT_MAX_TOUCH_POINTS);
    }
    return pos;
}

int GetTouchPointId(int index)
{
    if (index < 0 || index >= V2D_INPUT_MAX_TOUCH_POINTS) return -1;
    return s.touch_id[index];
}

int GetTouchPointCount(void)
{
    return s.touch_count;
}

/* ---- v2d extensions ---- */

const V2dInputState *v2d_input(void)
{
    return &s.pub;
}

void v2d_set_input_deadzone(float deadzone)
{
    if (deadzone < 0.0f) deadzone = 0.0f;
    if (deadzone > 0.9f) deadzone = 0.9f;
    s.deadzone = deadzone;
}

void v2d_set_rear_touch(int enable)
{
    s.rear_enabled = enable ? 1 : 0;
}
