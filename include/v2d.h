#ifndef V2D_H
#define V2D_H

#ifdef __cplusplus
extern "C" {
#endif

#define V2D_VERSION_STRING "0.1.0"

/* Library version string (e.g. "0.1.0"). */
const char *v2d_version(void);

/* Build identifier including the source revision and build time. */
const char *v2d_build_id(void);

/* Writable per-app data directory: "ux0:data/VITD00001". */
const char *v2d_user_dir(void);

/* Request the main loop to finish (WindowShouldClose() becomes true). */
void v2d_request_close(void);

/* Display pacing: 1 = 60 Hz, 2 = 30 Hz, 0 = uncapped (measurement only). */
void v2d_set_vblank_interval(int vblanks);

/* Record an axis-aligned solid quad in the current frame (rgba = 0xRRGGBBAA, straight alpha). */
void v2d_draw_quad(float x, float y, float w, float h, unsigned int rgba);

/* Canonical physical pad bits (V2dInputState.pad_*; platform-neutral, not SceCtrl bits). */
#define V2D_PAD_SELECT   (1u << 0)
#define V2D_PAD_START    (1u << 1)
#define V2D_PAD_UP       (1u << 2)
#define V2D_PAD_RIGHT    (1u << 3)
#define V2D_PAD_DOWN     (1u << 4)
#define V2D_PAD_LEFT     (1u << 5)
#define V2D_PAD_TRIANGLE (1u << 6)
#define V2D_PAD_CIRCLE   (1u << 7)
#define V2D_PAD_CROSS    (1u << 8)
#define V2D_PAD_SQUARE   (1u << 9)
#define V2D_PAD_L1       (1u << 10)
#define V2D_PAD_R1       (1u << 11)
#define V2D_PAD_L2       (1u << 12)
#define V2D_PAD_R2       (1u << 13)
#define V2D_PAD_L3       (1u << 14)
#define V2D_PAD_R3       (1u << 15)

#define V2D_INPUT_MAX_GAMEPADS 4
#define V2D_INPUT_MAX_TOUCH_POINTS 8

/* Read-only input snapshot for the current frame (S07 extension). */
typedef struct V2dInputState {
    unsigned long long timestamp_us;
    unsigned int pad_down;     /* canonical V2D_PAD_* bits, gamepad 0 */
    unsigned int pad_pressed;
    unsigned int pad_released;
    float axis[6];             /* GAMEPAD_AXIS_* values for gamepad 0 */
    int touch_count;
    int touch_id[V2D_INPUT_MAX_TOUCH_POINTS];
    float touch_x[V2D_INPUT_MAX_TOUCH_POINTS];
    float touch_y[V2D_INPUT_MAX_TOUCH_POINTS];
    int gamepad_count;
    unsigned int gamepad_ready_mask;
} V2dInputState;

/* Pointer to the current frame's input snapshot (valid until the next poll). */
const V2dInputState *v2d_input(void);

/* Per-axis stick deadzone (default 0.2, clamped to 0..0.9; 0 disables). */
void v2d_set_input_deadzone(float deadzone);

/* Enable/disable rear touch panel sampling (off by default). */
void v2d_set_rear_touch(int enable);

/* Close the current batch run without submitting (submission happens in EndDrawing). */
void v2d_flush(void);

#ifdef __cplusplus
}
#endif

#endif /* V2D_H */
