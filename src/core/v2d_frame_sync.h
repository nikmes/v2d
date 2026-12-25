#ifndef V2D_FRAME_SYNC_H
#define V2D_FRAME_SYNC_H

#include <stdint.h>

#define V2D_FRAME_SLOTS 8u
#define V2D_FRAMES_IN_FLIGHT 3u

typedef struct V2dFrameSync {
    volatile uint32_t *slots;
    uint32_t next_frame;
    uint32_t current_frame;
    uint32_t completed;
} V2dFrameSync;

void v2d_frame_sync_init(V2dFrameSync *fs, volatile uint32_t *slots);
uint32_t v2d_frame_sync_peek_next(const V2dFrameSync *fs);
uint32_t v2d_frame_sync_wait_target(const V2dFrameSync *fs, uint32_t frame);
void v2d_frame_sync_begin(V2dFrameSync *fs);
void v2d_frame_sync_end(V2dFrameSync *fs);
uint32_t v2d_frame_sync_current(const V2dFrameSync *fs);
uint32_t v2d_frame_sync_slot(uint32_t frame);
void v2d_frame_sync_poll(V2dFrameSync *fs);
uint32_t v2d_frame_sync_completed(const V2dFrameSync *fs);

#endif /* V2D_FRAME_SYNC_H */
