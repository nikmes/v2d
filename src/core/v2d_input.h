#ifndef V2D_INPUT_H
#define V2D_INPUT_H

#include <stdint.h>

#include "raylib.h"
#include "v2d.h"

#define V2D_INPUT_PORTS 4
#define V2D_INPUT_RAW_TOUCH 16
#define V2D_INPUT_SCREEN_W 960
#define V2D_INPUT_SCREEN_H 544
#define V2D_INPUT_DEADZONE_DEFAULT 0.2f
#define V2D_INPUT_KEY_QUEUE_MAX 16

typedef struct V2dInputPortRaw {
    int ready;
    uint32_t pad; /* canonical V2D_PAD_* bits */
    uint8_t lx, ly, rx, ry;
    uint8_t lt, rt;
} V2dInputPortRaw;

typedef struct V2dInputTouchRaw {
    int panel; /* 0 front, 1 rear */
    int id;
    int x;
    int y;
} V2dInputTouchRaw;

typedef struct V2dInputRaw {
    uint64_t timestamp_us;
    V2dInputPortRaw port[V2D_INPUT_PORTS];
    int touch_count;
    V2dInputTouchRaw touch[V2D_INPUT_RAW_TOUCH];
} V2dInputRaw;

/* Core lifecycle and platform hooks (portable, host-testable). */
void v2d__input_init(void);
void v2d__input_set_touch_panel(int panel, int min_x, int max_x, int min_y, int max_y);
int v2d__input_frame_begin(void);
void v2d__input_frame_end(void);
void v2d__input_update(const V2dInputRaw *raw);
int v2d__input_exit_requested(void);
int v2d__input_rear_enabled(void);

#endif /* V2D_INPUT_H */
