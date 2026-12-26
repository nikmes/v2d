/* Portable input snapshot: mapping, edges, deadzone, touch scaling, key queue. */
#include "v2d_input.h"
#include "v2d_gestures.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));
extern void v2d__platform_set_vibration(int port, int small, int large) __attribute__((weak));

#define V2D_KEY_REPEAT_DELAY_US    500000ull
#define V2D_KEY_REPEAT_INTERVAL_US 100000ull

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
    int char_queue[V2D_INPUT_KEY_QUEUE_MAX];
    int char_queue_count;
    uint8_t key_repeat[512];
    uint64_t key_repeat_next_us[512];
    Vector2 mouse_pos;
    Vector2 mouse_prev;
    float mouse_offset_x;
    float mouse_offset_y;
    float mouse_scale_x;
    float mouse_scale_y;
    unsigned int mouse_buttons;
    unsigned int mouse_prev_buttons;
    int cursor_hidden;
    int cursor_locked;
    int cursor_type;
    int vib_active[V2D_INPUT_PORTS];
    uint64_t vib_end_us[V2D_INPUT_PORTS];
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

static int key_to_char(int key)
{
    if (key == KEY_SPACE) return ' ';
    if (key >= KEY_A && key <= KEY_Z) return key - KEY_A + 'a';
    if (key >= KEY_ZERO && key <= KEY_NINE) return key - KEY_ZERO + '0';
    return 0;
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
    s.mouse_scale_x = 1.0f;
    s.mouse_scale_y = 1.0f;
    v2d__gestures_init();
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
    s.mouse_prev = s.mouse_pos;
    s.mouse_prev_buttons = s.mouse_buttons;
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
    V2D_PROF_BEGIN(V2D_PROF_SPAN_INPUT);
    if (!s.frame_open) {
        s.frame_open = 1;
        s.polled = 0;
        memcpy(s.prev, s.cur, sizeof(s.prev));
        s.mouse_prev = s.mouse_pos;
        s.mouse_prev_buttons = s.mouse_buttons;
    }

    s.timestamp_us = raw->timestamp_us;
    s.last_gamepad_button = GAMEPAD_BUTTON_UNKNOWN;
    s.key_queue_count = 0;
    s.char_queue_count = 0;

    for (int p = 1; p < V2D_INPUT_PORTS; p++) {
        if (s.vib_active[p] && s.timestamp_us >= s.vib_end_us[p]) {
            s.vib_active[p] = 0;
            if (v2d__platform_set_vibration) v2d__platform_set_vibration(p, 0, 0);
        }
    }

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
                if (p == 0) {
                    int ch = key_to_char(m->key);
                    if (ch && s.char_queue_count < V2D_INPUT_KEY_QUEUE_MAX) {
                        s.char_queue[s.char_queue_count++] = ch;
                    }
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
    int front_count = 0;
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
            if (panel == 0) front_count++;
        }
    }

    /* S17: key repeat, virtual mouse and touch gestures. */
    memset(s.key_repeat, 0, sizeof(s.key_repeat));
    for (int k = 1; k < 512; k++) {
        int down = key_bit_test(s.cur[0].key_down, k);
        int was_down = key_bit_test(s.prev[0].key_down, k);
        if (!down) {
            s.key_repeat_next_us[k] = 0;
            continue;
        }
        if (!was_down) {
            s.key_repeat_next_us[k] = s.timestamp_us + V2D_KEY_REPEAT_DELAY_US;
            continue;
        }
        if (s.key_repeat_next_us[k] != 0 && s.timestamp_us >= s.key_repeat_next_us[k]) {
            s.key_repeat[k] = 1;
            s.key_repeat_next_us[k] = s.timestamp_us + V2D_KEY_REPEAT_INTERVAL_US;
        }
    }

    if (front_count > 0) {
        s.mouse_pos.x = s.touch_x[0];
        s.mouse_pos.y = s.touch_y[0];
    }
    unsigned int buttons = 0;
    if (front_count > 0) buttons |= 1u << MOUSE_BUTTON_LEFT;
    if (front_count > 1) buttons |= 1u << MOUSE_BUTTON_RIGHT;
    if (front_count > 2) buttons |= 1u << MOUSE_BUTTON_MIDDLE;
    s.mouse_buttons = buttons;

    v2d__gestures_update(front_count, s.touch_x, s.touch_y, (double)s.timestamp_us / 1000000.0);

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
    V2D_PROF_END(V2D_PROF_SPAN_INPUT);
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

/* ---- S17 public input API ---- */

bool IsKeyPressedRepeat(int key)
{
    if (key <= 0 || key >= 512) return false;
    return s.key_repeat[key] != 0;
}

int GetCharPressed(void)
{
    if (s.char_queue_count <= 0) return 0;
    int value = s.char_queue[0];
    for (int i = 0; i < s.char_queue_count - 1; i++) s.char_queue[i] = s.char_queue[i + 1];
    s.char_queue[s.char_queue_count - 1] = 0;
    s.char_queue_count--;
    return value;
}

const char *GetKeyName(int key)
{
    switch (key) {
    case KEY_APOSTROPHE: return "'";
    case KEY_COMMA: return ",";
    case KEY_MINUS: return "-";
    case KEY_PERIOD: return ".";
    case KEY_SLASH: return "/";
    case KEY_ZERO: return "0";
    case KEY_ONE: return "1";
    case KEY_TWO: return "2";
    case KEY_THREE: return "3";
    case KEY_FOUR: return "4";
    case KEY_FIVE: return "5";
    case KEY_SIX: return "6";
    case KEY_SEVEN: return "7";
    case KEY_EIGHT: return "8";
    case KEY_NINE: return "9";
    case KEY_SEMICOLON: return ";";
    case KEY_EQUAL: return "=";
    case KEY_A: return "a";
    case KEY_B: return "b";
    case KEY_C: return "c";
    case KEY_D: return "d";
    case KEY_E: return "e";
    case KEY_F: return "f";
    case KEY_G: return "g";
    case KEY_H: return "h";
    case KEY_I: return "i";
    case KEY_J: return "j";
    case KEY_K: return "k";
    case KEY_L: return "l";
    case KEY_M: return "m";
    case KEY_N: return "n";
    case KEY_O: return "o";
    case KEY_P: return "p";
    case KEY_Q: return "q";
    case KEY_R: return "r";
    case KEY_S: return "s";
    case KEY_T: return "t";
    case KEY_U: return "u";
    case KEY_V: return "v";
    case KEY_W: return "w";
    case KEY_X: return "x";
    case KEY_Y: return "y";
    case KEY_Z: return "z";
    case KEY_LEFT_BRACKET: return "[";
    case KEY_BACKSLASH: return "\\";
    case KEY_RIGHT_BRACKET: return "]";
    case KEY_GRAVE: return "`";
    case KEY_SPACE: return "space";
    case KEY_ESCAPE: return "escape";
    case KEY_ENTER: return "enter";
    case KEY_TAB: return "tab";
    case KEY_BACKSPACE: return "backspace";
    case KEY_INSERT: return "insert";
    case KEY_DELETE: return "delete";
    case KEY_RIGHT: return "right";
    case KEY_LEFT: return "left";
    case KEY_DOWN: return "down";
    case KEY_UP: return "up";
    case KEY_PAGE_UP: return "page up";
    case KEY_PAGE_DOWN: return "page down";
    case KEY_HOME: return "home";
    case KEY_END: return "end";
    case KEY_CAPS_LOCK: return "caps lock";
    case KEY_SCROLL_LOCK: return "scroll lock";
    case KEY_NUM_LOCK: return "num lock";
    case KEY_PRINT_SCREEN: return "print screen";
    case KEY_PAUSE: return "pause";
    case KEY_F1: return "f1";
    case KEY_F2: return "f2";
    case KEY_F3: return "f3";
    case KEY_F4: return "f4";
    case KEY_F5: return "f5";
    case KEY_F6: return "f6";
    case KEY_F7: return "f7";
    case KEY_F8: return "f8";
    case KEY_F9: return "f9";
    case KEY_F10: return "f10";
    case KEY_F11: return "f11";
    case KEY_F12: return "f12";
    case KEY_LEFT_SHIFT: return "left shift";
    case KEY_LEFT_CONTROL: return "left control";
    case KEY_LEFT_ALT: return "left alt";
    case KEY_LEFT_SUPER: return "left super";
    case KEY_RIGHT_SHIFT: return "right shift";
    case KEY_RIGHT_CONTROL: return "right control";
    case KEY_RIGHT_ALT: return "right alt";
    case KEY_RIGHT_SUPER: return "right super";
    case KEY_KB_MENU: return "kb menu";
    case KEY_KP_0: return "kp 0";
    case KEY_KP_1: return "kp 1";
    case KEY_KP_2: return "kp 2";
    case KEY_KP_3: return "kp 3";
    case KEY_KP_4: return "kp 4";
    case KEY_KP_5: return "kp 5";
    case KEY_KP_6: return "kp 6";
    case KEY_KP_7: return "kp 7";
    case KEY_KP_8: return "kp 8";
    case KEY_KP_9: return "kp 9";
    case KEY_KP_DECIMAL: return "kp .";
    case KEY_KP_DIVIDE: return "kp /";
    case KEY_KP_MULTIPLY: return "kp *";
    case KEY_KP_SUBTRACT: return "kp -";
    case KEY_KP_ADD: return "kp +";
    case KEY_KP_ENTER: return "kp enter";
    case KEY_KP_EQUAL: return "kp =";
    default: return "";
    }
}

int SetGamepadMappings(const char *mappings)
{
    (void)mappings;
    static int logged;
    if (!logged) {
        logged = 1;
        input_log(LOG_DEBUG, "INPUT: SetGamepadMappings ignored (fixed Vita pad mapping)");
    }
    return 0;
}

void SetGamepadVibration(int gamepad, float leftMotor, float rightMotor, float duration)
{
    if (gamepad < 0 || gamepad >= V2D_INPUT_PORTS) return;
    if (leftMotor < 0.0f) leftMotor = 0.0f;
    if (leftMotor > 1.0f) leftMotor = 1.0f;
    if (rightMotor < 0.0f) rightMotor = 0.0f;
    if (rightMotor > 1.0f) rightMotor = 1.0f;
    if (gamepad == 0) {
        static int logged;
        if (!logged) {
            logged = 1;
            input_log(LOG_DEBUG, "INPUT: SetGamepadVibration ignored on internal pad (no actuator)");
        }
        return;
    }
    int small = (int)(rightMotor * 255.0f + 0.5f);
    int large = (int)(leftMotor * 255.0f + 0.5f);
    if (duration <= 0.0f) {
        s.vib_active[gamepad] = 0;
        s.vib_end_us[gamepad] = 0;
        if (v2d__platform_set_vibration) v2d__platform_set_vibration(gamepad, 0, 0);
        return;
    }
    if (duration > 3600.0f) duration = 3600.0f;
    if (v2d__platform_set_vibration) v2d__platform_set_vibration(gamepad, small, large);
    s.vib_active[gamepad] = 1;
    s.vib_end_us[gamepad] = s.timestamp_us + (uint64_t)(duration * 1000000.0f);
}

static Vector2 mouse_reported_position(void)
{
    Vector2 p;
    p.x = (s.mouse_pos.x + s.mouse_offset_x) * s.mouse_scale_x;
    p.y = (s.mouse_pos.y + s.mouse_offset_y) * s.mouse_scale_y;
    return p;
}

bool IsMouseButtonPressed(int button)
{
    if (button < 0 || button > MOUSE_BUTTON_BACK) return false;
    unsigned int bit = 1u << button;
    return (s.mouse_buttons & bit) && !(s.mouse_prev_buttons & bit);
}

bool IsMouseButtonDown(int button)
{
    if (button < 0 || button > MOUSE_BUTTON_BACK) return false;
    return (s.mouse_buttons & (1u << button)) != 0;
}

bool IsMouseButtonReleased(int button)
{
    if (button < 0 || button > MOUSE_BUTTON_BACK) return false;
    unsigned int bit = 1u << button;
    return !(s.mouse_buttons & bit) && (s.mouse_prev_buttons & bit);
}

bool IsMouseButtonUp(int button)
{
    if (button < 0 || button > MOUSE_BUTTON_BACK) return false;
    return (s.mouse_buttons & (1u << button)) == 0;
}

int GetMouseX(void)
{
    return (int)mouse_reported_position().x;
}

int GetMouseY(void)
{
    return (int)mouse_reported_position().y;
}

Vector2 GetMousePosition(void)
{
    return mouse_reported_position();
}

Vector2 GetMouseDelta(void)
{
    Vector2 d;
    d.x = (s.mouse_pos.x - s.mouse_prev.x) * s.mouse_scale_x;
    d.y = (s.mouse_pos.y - s.mouse_prev.y) * s.mouse_scale_y;
    return d;
}

void SetMousePosition(int x, int y)
{
    s.mouse_pos.x = (float)x;
    s.mouse_pos.y = (float)y;
    s.mouse_prev = s.mouse_pos;
}

void SetMouseOffset(int offsetX, int offsetY)
{
    s.mouse_offset_x = (float)offsetX;
    s.mouse_offset_y = (float)offsetY;
}

void SetMouseScale(float scaleX, float scaleY)
{
    s.mouse_scale_x = scaleX;
    s.mouse_scale_y = scaleY;
}

float GetMouseWheelMove(void)
{
    return 0.0f;
}

Vector2 GetMouseWheelMoveV(void)
{
    return (Vector2){ 0.0f, 0.0f };
}

void SetMouseCursor(int cursor)
{
    if (cursor < MOUSE_CURSOR_DEFAULT) cursor = MOUSE_CURSOR_DEFAULT;
    if (cursor > MOUSE_CURSOR_NOT_ALLOWED) cursor = MOUSE_CURSOR_NOT_ALLOWED;
    s.cursor_type = cursor;
}

void ShowCursor(void)
{
    s.cursor_hidden = 0;
}

void HideCursor(void)
{
    s.cursor_hidden = 1;
}

bool IsCursorHidden(void)
{
    return s.cursor_hidden != 0;
}

void DisableCursor(void)
{
    s.cursor_hidden = 1;
    s.cursor_locked = 1;
}

void EnableCursor(void)
{
    s.cursor_hidden = 0;
    s.cursor_locked = 0;
}

bool IsCursorOnScreen(void)
{
    Vector2 p = mouse_reported_position();
    return p.x >= 0.0f && p.x < (float)V2D_INPUT_SCREEN_W && p.y >= 0.0f &&
           p.y < (float)V2D_INPUT_SCREEN_H;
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
